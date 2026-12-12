-- ============================================================================
-- setup-tpcesim-permissions.sql
-- Sets up database permissions for running tpcesim
-- ============================================================================
-- 
-- This script grants the minimum required permissions for a user to run
-- tpcesim against a TPC-E database. Run this script as a database admin
-- after the TPC-E database has been created.
--
-- Usage:
--   1. Replace 'YourUserOrLogin' with the actual user/login name
--   2. Run this script against your TPC-E database
--
-- ============================================================================

USE [tpce];  -- Change to your TPC-E database name
GO

-- Replace 'YourUserOrLogin' with your actual user or login name
DECLARE @UserName NVARCHAR(128) = N'YourUserOrLogin';

-- ============================================================================
-- Option 1: Create a database user from a login (SQL Server / Windows Auth)
-- ============================================================================
-- Uncomment if you need to create the user first:
-- CREATE USER [YourUserOrLogin] FOR LOGIN [YourUserOrLogin];

-- ============================================================================
-- Option 2: Create a database user from an Entra principal (Azure SQL)
-- ============================================================================
-- Uncomment for Azure SQL with Entra authentication:
-- CREATE USER [user@domain.com] FROM EXTERNAL PROVIDER;

-- ============================================================================
-- Grant database roles for data access
-- ============================================================================
EXEC sp_addrolemember 'db_datareader', @UserName;
EXEC sp_addrolemember 'db_datawriter', @UserName;
GO

-- ============================================================================
-- Grant EXECUTE permission on all TPC-E stored procedures
-- ============================================================================

-- Broker-Volume transaction
GRANT EXECUTE ON [dbo].[BrokerVolumeFrame1] TO [YourUserOrLogin];

-- Customer-Position transaction
GRANT EXECUTE ON [dbo].[CustomerPositionFrame1] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[CustomerPositionFrame2] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[CustomerPositionFrame3] TO [YourUserOrLogin];

-- Market-Watch transaction
GRANT EXECUTE ON [dbo].[MarketWatchFrame1] TO [YourUserOrLogin];

-- Security-Detail transaction
GRANT EXECUTE ON [dbo].[SecurityDetailFrame1] TO [YourUserOrLogin];

-- Trade-Lookup transaction
GRANT EXECUTE ON [dbo].[TradeLookupFrame1] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeLookupFrame2] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeLookupFrame3] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeLookupFrame4] TO [YourUserOrLogin];

-- Trade-Order transaction
GRANT EXECUTE ON [dbo].[TradeOrderFrame1] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeOrderFrame2] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeOrderFrame3] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeOrderFrame4] TO [YourUserOrLogin];

-- Trade-Status transaction
GRANT EXECUTE ON [dbo].[TradeStatusFrame1] TO [YourUserOrLogin];

-- Trade-Update transaction
GRANT EXECUTE ON [dbo].[TradeUpdateFrame1] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeUpdateFrame2] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeUpdateFrame3] TO [YourUserOrLogin];

-- Administrative transactions (optional - only needed if using --admin-txns)
GRANT EXECUTE ON [dbo].[DataMaintenanceFrame1] TO [YourUserOrLogin];
GRANT EXECUTE ON [dbo].[TradeCleanupFrame1] TO [YourUserOrLogin];

-- ============================================================================
-- Alternative: Grant EXECUTE on all stored procedures in dbo schema
-- ============================================================================
-- If you prefer to grant execute on all procedures at once:
-- GRANT EXECUTE ON SCHEMA::dbo TO [YourUserOrLogin];

-- ============================================================================
-- Verify permissions
-- ============================================================================
PRINT 'Permissions granted successfully for user: YourUserOrLogin';
PRINT 'The user can now run tpcesim against this database.';
GO
