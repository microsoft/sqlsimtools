import pathlib
import sys
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))

import sqlpysim


class IdleRecoveryTests(unittest.TestCase):
    def test_only_explicit_settings_are_forwarded(self):
        cases = [
            ([], set()),
            (["-retry", "0"], {"ConnectRetryCount=0"}),
            (["-retrydelay", "10"], {"ConnectRetryInterval=10"}),
            (["-retry", "1", "-retrydelay", "5"],
             {"ConnectRetryCount=1", "ConnectRetryInterval=5"}),
        ]
        for options, expected in cases:
            with self.subTest(options=options), mock.patch.object(
                sys, "argv", ["sqlpysim.py", "-S", "server", "-E", *options]
            ), mock.patch.object(sqlpysim, "mssql_connect"):
                config, _, error = sqlpysim.validate_args(sqlpysim.parse_args())
                self.assertFalse(error)
                manager = sqlpysim.ConnectionManager(config)
                for connection_string in (manager.build_connection_string(),
                                          manager.get_masked_connection_string()):
                    actual = {part for part in connection_string.split(";")
                              if part.startswith("ConnectRetry")}
                    self.assertEqual(actual, expected)

    def test_idle_recovery_count_does_not_retry_login(self):
        failure = RuntimeError("login failed")
        with mock.patch.object(sqlpysim, "mssql_connect", side_effect=failure) as connect, \
             mock.patch.object(sqlpysim.time, "sleep"):
            manager = sqlpysim.ConnectionManager(sqlpysim.ConnectionConfig(retry_count=3))
            with self.assertRaises(RuntimeError) as raised:
                manager.connect()
            self.assertIs(raised.exception, failure)
            connect.assert_called_once()

    def test_raw_connection_string_rejects_retry_flags(self):
        for flag, value in (("-retry", "0"), ("-retrydelay", "5")):
            with self.subTest(flag=flag), mock.patch.object(
                sys, "argv", ["sqlpysim.py", "-c", "Server=server;Trusted_Connection=yes", flag, value]
            ):
                _, _, error = sqlpysim.validate_args(sqlpysim.parse_args())
                self.assertIn("With -c, set ConnectRetryCount and ConnectRetryInterval", error)

    def test_login_retry_recovers_and_bounds_attempts(self):
        failure = sqlpysim.DriverError("Connection failed", "[Microsoft][ODBC Driver 18 for SQL Server]TCP Provider: timed out")
        connection = mock.Mock()
        for outcomes, delays in (([failure, connection], [1]), ([failure] * 4, [1, 2, 4])):
            with self.subTest(delays=delays), mock.patch.object(
                sqlpysim, "mssql_connect", side_effect=outcomes
            ) as connect, mock.patch.object(sqlpysim.time, "sleep") as sleep:
                manager = sqlpysim.ConnectionManager(sqlpysim.ConnectionConfig(login_retry_count=3))
                if len(outcomes) == 2:
                    self.assertIs(manager.connect().connection, connection)
                else:
                    with self.assertRaises(sqlpysim.DriverError) as raised:
                        manager.connect()
                    self.assertIs(raised.exception, failure)
                self.assertEqual(connect.call_count, len(outcomes))
                self.assertEqual(sleep.call_args_list, [mock.call(delay) for delay in delays])

    def test_login_retry_does_not_retry_permanent_failures_or_without_opt_in(self):
        for count, detail in ((0, "TCP Provider: timed out"),
                              (3, "SSL Provider: certificate validation failed"),
                              (3, "Login failed for user")):
            failure = sqlpysim.DriverError("Connection failed", "[Microsoft][ODBC Driver 18 for SQL Server]" + detail)
            with self.subTest(count=count, detail=detail), mock.patch.object(
                sqlpysim, "mssql_connect", side_effect=failure
            ) as connect, mock.patch.object(sqlpysim.time, "sleep") as sleep:
                manager = sqlpysim.ConnectionManager(sqlpysim.ConnectionConfig(login_retry_count=count))
                with self.assertRaises(sqlpysim.DriverError):
                    manager.connect()
                connect.assert_called_once()
                sleep.assert_not_called()

    def test_login_retry_wait_can_be_cancelled(self):
        failure = sqlpysim.DriverError("Connection failed", "[Microsoft][ODBC Driver 18 for SQL Server]TCP Provider: timed out")
        stop = mock.Mock()
        stop.is_set.return_value = False
        stop.wait.return_value = True
        with mock.patch.object(sqlpysim, "mssql_connect", side_effect=failure) as connect:
            manager = sqlpysim.ConnectionManager(sqlpysim.ConnectionConfig(login_retry_count=3), stop=stop)
            with self.assertRaises(sqlpysim.RuntimeExpired):
                manager.connect()
            connect.assert_called_once()
            stop.wait.assert_called_once_with(1)
