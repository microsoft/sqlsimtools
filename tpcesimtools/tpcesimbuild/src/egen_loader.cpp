#include "schema_builder.h"
#include "egen_loader.h"
#include "egen_row_binding.h"
#include "timestamp_helper.h"
#include "EGenGenerateAndLoad.h"
#include "EGenLogFormatterTab.h"
#include "EGenVersion.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>

namespace tpcesimbuild {
namespace {

struct InputShape {
    const char* name;
    size_t fields;
};

const InputShape inputShapes[] = {
    {"AreaCode", 2}, {"Charge", 3}, {"CommissionRate", 6}, {"Company", 5},
    {"CompanyCompetitor", 3}, {"CompanySPRate", 2}, {"Exchange", 6},
    {"FemaleFirstName", 2}, {"Industry", 3}, {"LastName", 2}, {"MaleFirstName", 2},
    {"NonTaxableAccountName", 1}, {"Sector", 2}, {"Security", 6}, {"StatusType", 2},
    {"StreetName", 2}, {"StreetSuffix", 2}, {"TaxableAccountName", 1},
    {"TaxRatesCountry", 4}, {"TaxRatesDivision", 4}, {"TradeType", 4}, {"ZipCode", 5}
};

void validateInputs(const std::string& directory) {
    for (const auto& shape : inputShapes) {
        const auto file = std::filesystem::path(directory) / (std::string(shape.name) + ".txt");
        std::ifstream input(file);
        if (!input) throw std::runtime_error("Cannot read EGen input file: " + file.string());
        std::string line;
        size_t rows = 0;
        while (std::getline(input, line)) {
            ++rows;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line.find('\0') != std::string::npos ||
                1 + std::count(line.begin(), line.end(), '\t') != shape.fields) {
                throw std::runtime_error("Invalid EGen input shape: " + file.string() +
                    ", line " + std::to_string(rows) + " (expected " +
                    std::to_string(shape.fields) + " tab-delimited fields)");
            }
        }
        if (input.bad() || rows == 0) {
            throw std::runtime_error("Empty or unreadable EGen input file: " + file.string());
        }
    }
}

class GeneratorOutput : public TPCE::CGenerateAndLoadBaseOutput {
public:
    void OutputStart(std::string message) override { TS_OUT << message << std::endl; }
    void OutputProgress(std::string) override {}
    void OutputComplete(std::string message) override { TS_OUT << message << std::endl; }
    void OutputNewline() override {}
};

class GeneratorLogger : public TPCE::CBaseLogger {
public:
    explicit GeneratorLogger(TPCE::CBaseLogFormatter* formatter)
        : CBaseLogger(TPCE::eDriverEGenLoader, 0, formatter) {}
private:
    bool SendToLoggerImpl(const char*, const char*, const char* message) override {
        TS_OUT << message << std::endl;
        return true;
    }
};

class LoaderLifetime {
public:
    virtual ~LoaderLifetime() = default;
};
using ActiveLoaders = std::set<LoaderLifetime*>;

template<class Row>
class DatabaseLoader final : public TPCE::CBaseLoader<Row>, public LoaderLifetime {
public:
    DatabaseLoader(const BuildConfig& config, std::string table, ActiveLoaders& active)
        : config_(config), table_(std::move(table)), active_(active), columns_(egenBindings(row_)) {
        active_.insert(this);
    }
    ~DatabaseLoader() override { active_.erase(this); }

    void Init() override {
        if (loading_) fail("Init called before FinishLoad");
        if (!db_.isConnected()) {
            const bool connected = config_.accessToken.empty() ?
                db_.connect(config_.connectionString) : db_.connect(config_.connectionString, config_.accessToken);
            if (!connected) fail("connect");
            if (!config_.useExisting && !db_.useDatabase(config_.databaseName)) fail("select database");
            std::vector<std::string> results;
            if (!db_.executeQuery("SELECT DB_NAME()", results) ||
                results.size() != 1 || results[0] != config_.databaseName) {
                fail("verify target database identity");
            }
            if (!db_.executeQuery(
                    "SELECT name FROM sys.columns WHERE object_id = OBJECT_ID(N'dbo." +
                    table_ + "') ORDER BY column_id", results)) {
                fail("read target column definitions");
            }
            if (results.size() != columns_.size()) fail("target column count differs from EGen row");
            for (size_t i = 0; i < columns_.size(); ++i) {
                if (results[i] != columns_[i].name) {
                    fail("target column " + std::to_string(i + 1) + " must be " + columns_[i].name);
                }
            }
        }
        if (!db_.bcpInit("dbo." + table_)) fail("bcp_init");
        loading_ = true;
        pending_ = 0;
        for (size_t i = 0; i < columns_.size(); ++i) {
            auto& column = columns_[i];
            if (!db_.bcpBind(static_cast<int>(i + 1), column.data(), column.prefixLength(),
                             column.length, column.type)) {
                fail("bcp_bind " + column.name);
            }
        }
    }

    void WriteNextRecord(const Row& row) override {
        if (!loading_) fail("WriteNextRecord called before Init");
        row_ = row;
        for (auto& column : columns_) column.prepare();
        if (!db_.bcpSendRow()) fail("bcp_sendrow");
        if (++pending_ == 10000) Commit();
    }

    void Commit() override {
        if (!loading_) fail("Commit called before Init");
        int copied = 0;
        if (!db_.bcpBatch(&copied)) fail("bcp_batch");
        if (copied != pending_) fail("bcp_batch returned a different row count");
        pending_ = 0;
    }

    void FinishLoad() override {
        if (!loading_) fail("FinishLoad called before Init");
        int copied = 0;
        if (!db_.bcpDone(&copied)) fail("bcp_done");
        loading_ = false;
        if (copied != pending_) fail("bcp_done returned a different row count");
        pending_ = 0;
    }

private:
    [[noreturn]] void fail(const std::string& operation) const {
        throw std::runtime_error("EGen loader " + table_ + ": " + operation +
                                 ". " + db_.getLastError());
    }
    const BuildConfig& config_;
    std::string table_;
    ActiveLoaders& active_;
    ODBCHelper db_;
    Row row_{};
    std::vector<EgenColumnBinding> columns_;
    int pending_ = 0;
    bool loading_ = false;
};

class DatabaseLoaderFactory final : public TPCE::CBaseLoaderFactory {
public:
    explicit DatabaseLoaderFactory(const BuildConfig& config) : config_(config) {}
    ~DatabaseLoaderFactory() override {
        // EGen owns/deletes successful loaders; this also closes loaders abandoned by an exception.
        while (!active_.empty()) delete *active_.begin();
    }

#define LOADER(method, row, table) \
    TPCE::CBaseLoader<TPCE::row>* method() override { \
        return new DatabaseLoader<TPCE::row>(config_, table, active_); \
    }
    LOADER(CreateAccountPermissionLoader, ACCOUNT_PERMISSION_ROW, "ACCOUNT_PERMISSION")
    LOADER(CreateAddressLoader, ADDRESS_ROW, "ADDRESS")
    LOADER(CreateBrokerLoader, BROKER_ROW, "BROKER")
    LOADER(CreateCashTransactionLoader, CASH_TRANSACTION_ROW, "CASH_TRANSACTION")
    LOADER(CreateChargeLoader, CHARGE_ROW, "CHARGE")
    LOADER(CreateCommissionRateLoader, COMMISSION_RATE_ROW, "COMMISSION_RATE")
    LOADER(CreateCompanyCompetitorLoader, COMPANY_COMPETITOR_ROW, "COMPANY_COMPETITOR")
    LOADER(CreateCompanyLoader, COMPANY_ROW, "COMPANY")
    LOADER(CreateCustomerAccountLoader, CUSTOMER_ACCOUNT_ROW, "CUSTOMER_ACCOUNT")
    LOADER(CreateCustomerLoader, CUSTOMER_ROW, "CUSTOMER")
    LOADER(CreateCustomerTaxrateLoader, CUSTOMER_TAXRATE_ROW, "CUSTOMER_TAXRATE")
    LOADER(CreateDailyMarketLoader, DAILY_MARKET_ROW, "DAILY_MARKET")
    LOADER(CreateExchangeLoader, EXCHANGE_ROW, "EXCHANGE")
    LOADER(CreateFinancialLoader, FINANCIAL_ROW, "FINANCIAL")
    LOADER(CreateHoldingLoader, HOLDING_ROW, "HOLDING")
    LOADER(CreateHoldingHistoryLoader, HOLDING_HISTORY_ROW, "HOLDING_HISTORY")
    LOADER(CreateHoldingSummaryLoader, HOLDING_SUMMARY_ROW, "HOLDING_SUMMARY")
    LOADER(CreateIndustryLoader, INDUSTRY_ROW, "INDUSTRY")
    LOADER(CreateLastTradeLoader, LAST_TRADE_ROW, "LAST_TRADE")
    LOADER(CreateNewsItemLoader, NEWS_ITEM_ROW, "NEWS_ITEM")
    LOADER(CreateNewsXRefLoader, NEWS_XREF_ROW, "NEWS_XREF")
    LOADER(CreateSectorLoader, SECTOR_ROW, "SECTOR")
    LOADER(CreateSecurityLoader, SECURITY_ROW, "SECURITY")
    LOADER(CreateSettlementLoader, SETTLEMENT_ROW, "SETTLEMENT")
    LOADER(CreateStatusTypeLoader, STATUS_TYPE_ROW, "STATUS_TYPE")
    LOADER(CreateTaxRateLoader, TAX_RATE_ROW, "TAXRATE")
    LOADER(CreateTradeHistoryLoader, TRADE_HISTORY_ROW, "TRADE_HISTORY")
    LOADER(CreateTradeLoader, TRADE_ROW, "TRADE")
    LOADER(CreateTradeRequestLoader, TRADE_REQUEST_ROW, "TRADE_REQUEST")
    LOADER(CreateTradeTypeLoader, TRADE_TYPE_ROW, "TRADE_TYPE")
    LOADER(CreateWatchItemLoader, WATCH_ITEM_ROW, "WATCH_ITEM")
    LOADER(CreateWatchListLoader, WATCH_LIST_ROW, "WATCH_LIST")
    LOADER(CreateZipCodeLoader, ZIP_CODE_ROW, "ZIP_CODE")
#undef LOADER

private:
    const BuildConfig& config_;
    ActiveLoaders active_;
};

} // namespace

std::string validateEgenSettings(const BuildConfig& config) {
    if (config.scaleFactor < 1000 || config.scaleFactor > 50000 || config.scaleFactor % 1000 != 0)
        return "EGen customer count (-s) must be 1000..50000 in multiples of 1000";
    if (config.egenScaleFactor < 1 || config.egenScaleFactor > 1000000)
        return "EGen scale (-egen-scale) must be 1..1000000 customers per tpsE";
    if (config.daysInitialTrades < 1 || config.daysInitialTrades > 3650)
        return "EGen initial trade days (-egen-days) must be 1..3650";
    if (config.egenInputPath.empty())
        return "EGen input directory is required (-egen-input <path-to-flat_in>)";
    if (config.egenInputPath.size() >= TPCE::iMaxPath)
        return "EGen input directory exceeds the kit path length limit";
    return {};
}

std::string egenVersion() {
    INT32 major, minor, revision, beta;
    TPCE::GetEGenVersion(major, minor, revision, beta);
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(revision) +
           (beta ? "-beta" + std::to_string(beta) : "");
}

struct EgenDataset::Impl {
    BuildConfig config;
    std::unique_ptr<TPCE::DataFileManager> files;
    explicit Impl(const BuildConfig& value) : config(value) {
        const auto error = validateEgenSettings(config);
        if (!error.empty()) throw std::runtime_error(error);
        validateInputs(config.egenInputPath);
        files = std::make_unique<TPCE::DataFileManager>(config.egenInputPath,
            config.scaleFactor, config.scaleFactor, TPCE::DataFileManager::IMMEDIATE_LOAD);
    }
};

EgenDataset::EgenDataset(const BuildConfig& config) : impl_(std::make_unique<Impl>(config)) {}
EgenDataset::~EgenDataset() = default;

void EgenDataset::load() {
    auto& config = impl_->config;
    DatabaseLoaderFactory factory(config);
    GeneratorOutput output;
    TPCE::CLogFormatTab formatter;
    GeneratorLogger logger(&formatter);
    std::vector<char> input(config.egenInputPath.begin(), config.egenInputPath.end());
    input.push_back('\0');
    TPCE::CGenerateAndLoad generator(*impl_->files, config.scaleFactor, 1, config.scaleFactor,
        1000, config.egenScaleFactor, config.daysInitialTrades, &factory, &logger, &output, input.data());
    TS_OUT << "Loading official TPC-E EGen " << egenVersion() << " data (customer start 1, "
           << config.scaleFactor << " customers, " << config.egenScaleFactor
           << " customers/tpsE, " << config.daysInitialTrades << " initial trade days)" << std::endl;
    generator.GenerateAndLoadFixedTables();
    generator.GenerateAndLoadScalingTables();
    generator.GenerateAndLoadGrowingTables();
}

void EgenDataset::writeMetadata(ODBCHelper& db) const {
    const auto& config = impl_->config;
    const std::string sql =
        "CREATE TABLE dbo.TPCESIM_EGEN_METADATA ("
        "FORMAT_VERSION INT NOT NULL PRIMARY KEY CHECK (FORMAT_VERSION = 2),"
        "GENERATOR VARCHAR(32) NOT NULL, EGEN_VERSION VARCHAR(32) NOT NULL,"
        "CUSTOMER_COUNT BIGINT NOT NULL, ACTIVE_CUSTOMER_COUNT BIGINT NOT NULL,"
        "SCALE_FACTOR INT NOT NULL, DAYS_INITIAL_TRADES INT NOT NULL,"
        "START_CUSTOMER_ID BIGINT NOT NULL); "
        "INSERT INTO dbo.TPCESIM_EGEN_METADATA VALUES (2, 'TPC-E EGen', '" + egenVersion() + "', " +
        std::to_string(config.scaleFactor) + ", " + std::to_string(config.scaleFactor) + ", " +
        std::to_string(config.egenScaleFactor) + ", " + std::to_string(config.daysInitialTrades) + ", 1)";
    if (!db.executeDDL(sql)) throw std::runtime_error("Cannot persist EGen provenance: " + db.getLastError());
}

} // namespace tpcesimbuild
