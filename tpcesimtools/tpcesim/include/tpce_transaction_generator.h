#pragma once

#include "tpce_transactions.h"
#include <memory>
#include <random>
#include <vector>

namespace tpcesim {

/**
 * TPC-E Transaction Mix Generator
 * Generates transaction types according to TPC-E specification mix ratios
 * Uses "card deck shuffle" algorithm to ensure proper distribution
 */
class TPCETransactionMixGenerator {
public:
    explicit TPCETransactionMixGenerator(const TPCETransactionMix& mix = TPCETransactionMix());
    
    /**
     * Generate next transaction type
     * Uses Knuth shuffle algorithm to ensure proper mix distribution
     */
    TPCETransactionType generateNextTransactionType();
    
    /**
     * Create transaction object for the given type
     */
    std::unique_ptr<TPCETransaction> createTransaction(TPCETransactionType type);
    
    /**
     * Get current mix settings
     */
    const TPCETransactionMix& getTransactionMix() const { return mix_; }

private:
    void rebuildTransactionArray();
    
    TPCETransactionMix mix_;
    std::vector<TPCETransactionType> transactionArray_;
    size_t currentIndex_;
    std::mt19937 rng_;
};

/**
 * TPC-E Transaction Input Generator
 * Generates appropriate input parameters for each transaction type
 * based on TPC-E specification requirements
 */
class TPCETransactionInputGenerator {
public:
    TPCETransactionInputGenerator(int64_t startCustomerId, int64_t customerCount, 
                                 int scaleFactor);
    
    /**
     * Generate input for a transaction
     * @param transaction Transaction object to populate with input
     */
    void generateTransactionInput(TPCETransaction& transaction);
    
    /**
     * Select a random customer ID using non-uniform distribution
     * 90% of transactions go to 10% of customers (hot customers)
     */
    int64_t selectCustomerId();
    
    /**
     * Set the scale factor
     */
    void setScaleFactor(int scaleFactor) { scaleFactor_ = scaleFactor; }
    
    /**
     * Get current scale factor
     */
    int getScaleFactor() const { return scaleFactor_; }

private:
    int64_t startCustomerId_;
    int64_t customerCount_;
    int scaleFactor_;
    std::mt19937 rng_;
};

} // namespace tpcesim
