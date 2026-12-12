#pragma once

#include "odbc_connection.h"
#include <TxnHarnessDBInterface.h>
#include <optional>
#include <functional>

namespace tpcesim {

using EGenSqlRow = std::vector<std::optional<std::string>>;
struct EGenSqlResult {
    size_t columns = 0;
    std::vector<EGenSqlRow> rows;
};
using EGenSqlResults = std::vector<EGenSqlResult>;

struct EGenRestartWork {
    std::vector<TPCE::TTradeRequest> submitted;
    std::vector<TPCE::TTradeRequest> pending;
};

class EGenSqlSession {
public:
    virtual ~EGenSqlSession() = default;
    virtual EGenSqlResults execute(const std::string& sql,
                                  const std::vector<std::string>& parameters = {}) = 0;
    virtual void begin(const std::string& isolation) = 0;
    virtual void commit() = 0;
    virtual void rollback() = 0;
};

// Read-only startup extraction; the caller must hold the database-wide run lease.
EGenRestartWork loadEGenRestartWork(EGenSqlSession& session, bool recover);

class EGenOdbcSession final : public EGenSqlSession {
public:
    explicit EGenOdbcSession(ODBCConnection& connection) : connection_(connection) {}
    EGenSqlResults execute(const std::string&, const std::vector<std::string>& = {}) override;
    void setDeadline(std::chrono::steady_clock::time_point deadline) { deadline_ = deadline; }
    void begin(const std::string& isolation) override;
    void commit() override;
    void rollback() override;
private:
    ODBCConnection& connection_;
    std::chrono::steady_clock::time_point deadline_ = std::chrono::steady_clock::time_point::max();
};

class EGenSqlAdapter final :
    public TPCE::CBrokerVolumeDBInterface, public TPCE::CCustomerPositionDBInterface,
    public TPCE::CMarketWatchDBInterface, public TPCE::CSecurityDetailDBInterface,
    public TPCE::CTradeLookupDBInterface, public TPCE::CTradeOrderDBInterface,
    public TPCE::CTradeStatusDBInterface, public TPCE::CTradeUpdateDBInterface,
    public TPCE::CTradeResultDBInterface, public TPCE::CMarketFeedDBInterface,
    public TPCE::CDataMaintenanceDBInterface, public TPCE::CTradeCleanupDBInterface {
public:
    explicit EGenSqlAdapter(EGenSqlSession& session) : session_(session) {}
    void begin(const std::string& isolation);
    void finish();
    void confirmCommitted();
    void rollback();
    void validateDataset(int64_t customers, int scale, int days);
    std::vector<TPCE::TTradeRequest> takeCommittedRequests();

#define EGEN_FRAME(name) void Do##name(const TPCE::T##name##Input*, TPCE::T##name##Output*) override;
    EGEN_FRAME(BrokerVolumeFrame1)
    EGEN_FRAME(CustomerPositionFrame1)
    EGEN_FRAME(CustomerPositionFrame2)
    EGEN_FRAME(MarketWatchFrame1)
    EGEN_FRAME(SecurityDetailFrame1)
    EGEN_FRAME(TradeLookupFrame1)
    EGEN_FRAME(TradeLookupFrame2)
    EGEN_FRAME(TradeLookupFrame3)
    EGEN_FRAME(TradeLookupFrame4)
    EGEN_FRAME(TradeOrderFrame1)
    EGEN_FRAME(TradeOrderFrame2)
    EGEN_FRAME(TradeOrderFrame3)
    EGEN_FRAME(TradeOrderFrame4)
    EGEN_FRAME(TradeStatusFrame1)
    EGEN_FRAME(TradeUpdateFrame1)
    EGEN_FRAME(TradeUpdateFrame2)
    EGEN_FRAME(TradeUpdateFrame3)
    EGEN_FRAME(TradeResultFrame1)
    EGEN_FRAME(TradeResultFrame2)
    EGEN_FRAME(TradeResultFrame3)
    EGEN_FRAME(TradeResultFrame4)
    EGEN_FRAME(TradeResultFrame6)
#undef EGEN_FRAME
    void DoCustomerPositionFrame3() override;
    void DoTradeOrderFrame5() override;
    void DoTradeOrderFrame6() override;
    void DoTradeResultFrame5(const TPCE::TTradeResultFrame5Input*) override;
    void DoMarketFeedFrame1(const TPCE::TMarketFeedFrame1Input*, TPCE::TMarketFeedFrame1Output*,
                           TPCE::CSendToMarketInterface*) override;
    void DoDataMaintenanceFrame1(const TPCE::TDataMaintenanceFrame1Input*) override;
    void DoTradeCleanupFrame1(const TPCE::TTradeCleanupFrame1Input*) override;
private:
    EGenSqlResults call(const std::string& name, const std::vector<std::string>& params);
    void commitOpenTransaction();
    EGenSqlSession& session_;
    std::vector<TPCE::TTradeRequest> committedRequests_;
    bool active_ = false;
    bool committed_ = false;
};

struct EGenExecutionOutcome {
    bool committed = false;
    bool expectedRollback = false;
    std::string error;
    std::chrono::steady_clock::time_point completedAt;
    std::chrono::microseconds duration{};
};
EGenExecutionOutcome executeEGenTransaction(EGenSqlAdapter& db, const std::string& isolation,
                                            const std::function<int()>& harness);
}
