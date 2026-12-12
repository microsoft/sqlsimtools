#include "schema_builder.h"
#include "egen_loader.h"
#include "egen_row_binding.h"
#include "tpce_tables.h"
#include "procedure_normalization.h"
#include "DataFileManager.h"
#include "StatusTypeTable.h"
#include <iostream>
#include <sstream>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

template<class Row>
void checkSchema(const std::string& table) {
    Row row{};
    const auto columns = tpcesimbuild::egenBindings(row);
    std::string ddl;
    for (const auto& candidate : tpcesimbuild::TPCETables::getTableDDL()) {
        if (candidate.find("CREATE TABLE " + table + " (") != std::string::npos) ddl = candidate;
    }
    require(!ddl.empty(), "Missing schema for " + table);
    std::istringstream lines(ddl);
    std::string line;
    size_t index = 0;
    while (std::getline(lines, line)) {
        std::istringstream tokens(line);
        std::string name, type;
        tokens >> name >> type;
        if (name.empty() || name == "CREATE" || name == ")" || name == ");" ||
            name == "PRIMARY" || name == "CONSTRAINT" || name == "FOREIGN" ||
            name == "UNIQUE" || name == "CHECK") continue;
        while (!type.empty() && (type.back() == ',' || type.back() == ';')) type.pop_back();
        const auto baseType = type.substr(0, type.find('('));
        require(baseType == "CHAR" || baseType == "VARCHAR" || baseType == "BIGINT" ||
            baseType == "INT" || baseType == "SMALLINT" || baseType == "TINYINT" ||
            baseType == "BIT" || baseType == "DECIMAL" || baseType == "NUMERIC" ||
            baseType == "DATE" || baseType == "DATETIME",
            "Unsupported schema column declaration in " + table + ": " + line);
        require(index < columns.size() && columns[index].name == name,
                "EGen/schema column order mismatch in " + table + "." + name);
        const auto& column = columns[index++];
        if (column.text) {
            require(baseType == "CHAR" || baseType == "VARCHAR", "Text type mismatch: " + name);
            if (type.find("(MAX)") == std::string::npos) {
                const auto capacity = std::stoul(type.substr(type.find('(') + 1));
                require(column.capacity - 1 <= capacity, "Schema truncates EGen field " + name);
            }
        } else if (column.type == SQLDATETIME2N) {
            require(baseType == "DATE", "Date type mismatch: " + name);
        } else if (column.type == SQLDATETIME) {
            require(baseType == "DATETIME", "Datetime type mismatch: " + name);
        }
    }
    require(index == columns.size(), "EGen/schema column count mismatch in " + table);
}

template<class Operation>
void rejects(Operation operation, const std::string& fragment) {
    try {
        operation();
    } catch (const std::exception& error) {
        require(std::string(error.what()).find(fragment) != std::string::npos,
                "Expected diagnostic '" + fragment + "', got: " + error.what());
        return;
    }
    throw std::runtime_error("Expected failure: " + fragment);
}

std::int64_t indicator(tpcesimbuild::EgenColumnBinding& column) {
    column.prepare();
    std::int64_t length;
    std::memcpy(&length, column.data(), sizeof(length));
    return length;
}

void checkNormalization() {
    using tpcesimbuild::normalizeProcedureTransactions;
    using tpcesimbuild::normalizeProcedureForDeployment;
    const std::string original =
        "-- BEGIN TRANSACTION in a notice stays unchanged\n"
        "CREATE PROCEDURE dbo.Frame AS\n"
        "BEGIN\n"
        "  /* COMMIT TRANSACTION; /* nested */ BEGIN TRAN */\n"
        "  BEGIN TRANSACTION -- preserve this comment\n"
        "  SELECT 'COMMIT TRANSACTION; it''s text', [BEGIN TRANSACTION]\n"
        "  COMMIT TRANSACTION;\n"
        "END\n";
    const auto normalized = normalizeProcedureTransactions(original);
    require(normalized.find("-- BEGIN TRANSACTION in a notice stays unchanged") == 0,
            "Normalization changed notice comments");
    require(normalized.find("/* COMMIT TRANSACTION; /* nested */ BEGIN TRAN */") != std::string::npos &&
            normalized.find("-- preserve this comment") != std::string::npos,
            "Normalization changed transaction-like comments");
    require(normalized.find("BEGIN\n") != std::string::npos &&
            normalized.find("END\n") != std::string::npos &&
            normalized.find("SELECT 'COMMIT TRANSACTION; it''s text', [BEGIN TRANSACTION]") != std::string::npos,
            "Normalization changed ordinary blocks, literals or identifiers");
    require(normalized.find("  BEGIN TRANSACTION") == std::string::npos &&
            normalized.find("  COMMIT TRANSACTION;") == std::string::npos,
            "Normalization left executable cross-procedure boundaries");
    require(normalizeProcedureTransactions(normalized) == normalized, "Normalization must be idempotent");
    const std::string script = "BEGIN TRANSACTION\nCREATE TABLE t (i INT)\nCOMMIT TRANSACTION\n";
    require(normalizeProcedureTransactions(script) == script, "Non-procedure script was normalized");
    const std::string alter = "ALTER PROCEDURE p AS\nBEGIN TRANSACTION\n";
    require(normalizeProcedureTransactions(alter) == alter, "Non-CREATE batch was normalized");
    rejects([&] { normalizeProcedureTransactions("CREATE PROCEDURE p AS\nBEGIN TRANSACTION named\n"); },
            "Unsupported transaction syntax");
    rejects([&] { normalizeProcedureTransactions("CREATE PROCEDURE p AS\nSELECT 1; COMMIT TRANSACTION\n"); },
            "Unsupported transaction syntax");
    rejects([&] { normalizeProcedureTransactions("CREATE PROCEDURE p AS\nBEGIN TRAN\n"); },
            "Unsupported transaction syntax");
    rejects([&] { normalizeProcedureTransactions("CREATE PROCEDURE p AS\nROLLBACK TRANSACTION\n"); },
            "Unsupported transaction syntax");
    rejects([&] { normalizeProcedureTransactions("CREATE PROCEDURE p AS\nBEGIN\nTRANSACTION\n"); },
            "Unsupported transaction syntax");
    rejects([&] { normalizeProcedureTransactions("CREATE PROCEDURE p AS\nSELECT 'unterminated"); },
            "Unterminated literal/comment");

    const std::string preservedHints =
        "-- TRADE_TYPE WITH (INDEX(IX_TT_NC_index0))\n"
        "SELECT 'TRADE_TYPE WITH (INDEX(PK_TRADE_TYPE))', "
        "[TRADE_TYPE WITH (INDEX(IX_TT_NC_index1))]\n"
        "FROM HOLDING_SUMMARY WITH (UPDLOCK)\n"
        "JOIN OTHER_TABLE WITH (INDEX(IX_TT_NC_index0)) ON 1=1\n"
        "JOIN TRADE_TYPE WITH (INDEX(IX_OTHER)) ON 1=1\n"
        "JOIN TRADE_TYPE WITH (INDEX(IX_TT_NC_index64)) ON 1=1\n"
        "JOIN TRADE_TYPE WITH (INDEX(PK_TRADE_TYPE), UPDLOCK) ON 1=1\n"
        "JOIN OTHER_TRADE_TYPE WITH (INDEX(PK_TRADE_TYPE)) ON 1=1\n";
    const std::string removableHint = " WITH /* preserve hint comment */ (INDEX(IX_TT_NC_index63))";
    std::string blankedHint = removableHint;
    for (size_t i = 0; i < blankedHint.size(); ++i) {
        if ((i >= removableHint.find("WITH") && i < removableHint.find("/*")) ||
            i >= removableHint.find("(INDEX")) blankedHint[i] = ' ';
    }
    const std::string hintPrefix = "CREATE PROC p AS\nSELECT * FROM TRADE_TYPE";
    const std::string hintSuffix = " ON 1=1\n" + preservedHints;
    const auto hinted = hintPrefix + removableHint + hintSuffix;
    require(normalizeProcedureForDeployment(hinted) == hintPrefix + blankedHint + hintSuffix,
            "Deployment normalization changed unrelated hints, comments, literals or identifiers");
    const std::string nonProcedureHint = "SELECT * FROM TRADE_TYPE WITH (INDEX(PK_TRADE_TYPE))\n";
    require(normalizeProcedureForDeployment(nonProcedureHint) == nonProcedureHint,
            "Deployment normalization changed a non-procedure batch");
    require(normalizeProcedureForDeployment(original) == normalized,
            "Deployment normalization changed the transaction normalization contract");

}

} // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "Usage: egen_loader_test <official-flat_in-directory>");
        tpcesimbuild::BuildConfig config;
        config.egenInputPath = argv[1];
        tpcesimbuild::EgenDataset validated(config);
        checkNormalization();

        auto invalid = config;
        invalid.scaleFactor = 500;
        rejects([&] { tpcesimbuild::EgenDataset data(invalid); }, "customer count");
        invalid.scaleFactor = 1500;
        rejects([&] { tpcesimbuild::EgenDataset data(invalid); }, "multiples of 1000");
        invalid = config;
        invalid.egenScaleFactor = 0;
        rejects([&] { tpcesimbuild::EgenDataset data(invalid); }, "-egen-scale");
        invalid = config;
        invalid.daysInitialTrades = 0;
        rejects([&] { tpcesimbuild::EgenDataset data(invalid); }, "-egen-days");
        invalid = config;
        invalid.egenInputPath.clear();
        rejects([&] { tpcesimbuild::EgenDataset data(invalid); }, "-egen-input");
        invalid.egenInputPath = config.egenInputPath + "\\missing-egen-input-files";
        rejects([&] { tpcesimbuild::EgenDataset data(invalid); }, "Cannot read EGen input file");

        TPCE::DataFileManager files(config.egenInputPath, 1000, 1000);
        TPCE::CStatusTypeTable statuses(files.StatusTypeDataFile());
        size_t count = 0;
        while (statuses.GenerateNextRecord()) {
            auto row = statuses.GetRow();
            auto columns = tpcesimbuild::egenBindings(row);
            require(columns.size() == 2 && columns[0].name == "ST_ID" &&
                    columns[1].name == "ST_NAME", "Status column mapping");
            if (count++ == 0) {
                require(std::string(row.ST_ID) == "CMPT" && std::string(row.ST_NAME) == "Completed",
                        "Expected official first status record");
                require(indicator(columns[0]) == 4 && indicator(columns[1]) == 9,
                        "Status string lengths must not include null terminators");
            }
        }
        require(count == 5, "Expected five official status records, not synthetic INAC");

#define CHECK(row, table) checkSchema<TPCE::row>(table)
        CHECK(ACCOUNT_PERMISSION_ROW, "ACCOUNT_PERMISSION");
        CHECK(ADDRESS_ROW, "ADDRESS");
        CHECK(BROKER_ROW, "BROKER");
        CHECK(CASH_TRANSACTION_ROW, "CASH_TRANSACTION");
        CHECK(CHARGE_ROW, "CHARGE");
        CHECK(COMMISSION_RATE_ROW, "COMMISSION_RATE");
        CHECK(COMPANY_ROW, "COMPANY");
        CHECK(COMPANY_COMPETITOR_ROW, "COMPANY_COMPETITOR");
        CHECK(CUSTOMER_ROW, "CUSTOMER");
        CHECK(CUSTOMER_ACCOUNT_ROW, "CUSTOMER_ACCOUNT");
        CHECK(CUSTOMER_TAXRATE_ROW, "CUSTOMER_TAXRATE");
        CHECK(DAILY_MARKET_ROW, "DAILY_MARKET");
        CHECK(EXCHANGE_ROW, "EXCHANGE");
        CHECK(FINANCIAL_ROW, "FINANCIAL");
        CHECK(HOLDING_ROW, "HOLDING");
        CHECK(HOLDING_HISTORY_ROW, "HOLDING_HISTORY");
        CHECK(HOLDING_SUMMARY_ROW, "HOLDING_SUMMARY");
        CHECK(INDUSTRY_ROW, "INDUSTRY");
        CHECK(LAST_TRADE_ROW, "LAST_TRADE");
        CHECK(NEWS_ITEM_ROW, "NEWS_ITEM");
        CHECK(NEWS_XREF_ROW, "NEWS_XREF");
        CHECK(SECTOR_ROW, "SECTOR");
        CHECK(SECURITY_ROW, "SECURITY");
        CHECK(SETTLEMENT_ROW, "SETTLEMENT");
        CHECK(STATUS_TYPE_ROW, "STATUS_TYPE");
        CHECK(TAX_RATE_ROW, "TAXRATE");
        CHECK(TRADE_ROW, "TRADE");
        CHECK(TRADE_HISTORY_ROW, "TRADE_HISTORY");
        CHECK(TRADE_REQUEST_ROW, "TRADE_REQUEST");
        CHECK(TRADE_TYPE_ROW, "TRADE_TYPE");
        CHECK(WATCH_ITEM_ROW, "WATCH_ITEM");
        CHECK(WATCH_LIST_ROW, "WATCH_LIST");
        CHECK(ZIP_CODE_ROW, "ZIP_CODE");
#undef CHECK

        TPCE::ADDRESS_ROW address{};
        auto addressColumns = tpcesimbuild::egenBindings(address);
        require(indicator(addressColumns[2]) == SQL_NULL_DATA,
                "EGen absent nullable address line must be NULL");
        require(indicator(addressColumns[3]) == 0,
                "Required empty character data must remain empty, not become NULL");
        std::strcpy(address.AD_LINE2, "Suite 2");
        require(indicator(addressColumns[2]) == 7, "Nullable text binding must update for each row");

        TPCE::CUSTOMER_ROW customer{};
        customer.C_ID = 4300000001LL;
        customer.C_TIER = 3;
        customer.C_GNDR = 'F';
        customer.C_DOB.Set(1982, 6, 7);
        auto customerColumns = tpcesimbuild::egenBindings(customer);
        customerColumns[8].prepare();
        require(customerColumns[0].type == SQLINT8 &&
                *static_cast<long long*>(customerColumns[0].data()) == 4300000001LL,
                "EGen shifted identifiers must retain 64 bits");
        require(customerColumns[6].type == SQLCHARACTER &&
                customerColumns[7].type == SQLINT1, "Gender text and numeric tier must remain distinct");
        require(customerColumns[8].timestamp.year == 1982 && customerColumns[8].timestamp.month == 6 &&
                customerColumns[8].timestamp.day == 7, "Typed EGen date conversion");
        TPCE::LAST_TRADE_ROW lastTrade{};
        lastTrade.LT_DTS.Set(2005, 1, 3, 10, 11, 12, 274);
        auto tradeColumns = tpcesimbuild::egenBindings(lastTrade);
        void* const boundAddress = tradeColumns[1].data();
        tradeColumns[1].prepare();
        require(tradeColumns[1].type == SQLDATETIME &&
                tradeColumns[1].legacyTimestamp.dtdays ==
                    TPCE::CDateTime::YMDtoDayno(2005, 1, 3) - TPCE::CDateTime::YMDtoDayno(1900, 1, 1) &&
                tradeColumns[1].legacyTimestamp.dttime == ((10 * 3600 + 11 * 60 + 12) * 1000 + 274) * 3 / 10,
                "Datetime must match official EGen SQLDATETIME representation");
        lastTrade.LT_DTS.Set(2005, 1, 4);
        tradeColumns[1].prepare();
        require(tradeColumns[1].data() == boundAddress, "BCP date buffer address changed between rows");

        std::memset(address.AD_LINE2, 'x', sizeof(address.AD_LINE2));
        rejects([&] { addressColumns[2].prepare(); }, "Unterminated EGen field AD_LINE2");
        std::cout << "EGen builder offline tests passed (no database connection).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
