import contextlib
import io
import json
import pathlib
import sys
import threading
import time
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))

import sqlpysim


class CancelledError(Exception):
    sqlstate = "HY008"


class BlockingCursor:
    def __init__(self, phase="execute"):
        self.phase = phase
        self.active = threading.Event()
        self.cancelled = threading.Event()
        self.messages = []
        self.description = [("value",)] if phase == "fetch" else None
        self.rowcount = -1
        self.closed = False

    def _block(self, phase):
        if self.phase == phase:
            self.active.set()
            if not self.cancelled.wait(5):
                raise AssertionError("Cancellation was never requested")
            raise CancelledError("HY008: Operation canceled")

    def execute(self, sql):
        self._block("execute")

    def fetchall(self):
        self._block("fetch")
        return []

    def nextset(self):
        self._block("nextset")
        return False

    def cancel(self):
        if self.active.is_set():
            self.cancelled.set()

    def close(self):
        self.closed = True


class MaxRuntimeTests(unittest.TestCase):
    def test_deadline_cancels_execute_fetch_and_nextset(self):
        for phase in ("execute", "fetch", "nextset"):
            with self.subTest(phase=phase):
                cursor = BlockingCursor(phase)
                runtime = sqlpysim.RuntimeLimit(1, threading.Event(), sqlpysim.MetricsCollector())
                executor = sqlpysim.QueryExecutor(
                    mock.Mock(cursor=mock.Mock(return_value=cursor)), quiet=True, runtime=runtime)
                started = time.monotonic()
                runtime.start()
                try:
                    result = executor.execute_batch("SELECT 1", 1)
                    self.assertTrue(result.cancelled)
                    self.assertTrue(runtime.reached)
                    self.assertLess(time.monotonic() - started, 4)
                    self.assertTrue(cursor.closed)
                    self.assertFalse(runtime.cursors)
                finally:
                    executor.close()
                    runtime.finish()

    def test_expired_deadline_does_not_create_new_cursor(self):
        runtime = sqlpysim.RuntimeLimit(1, threading.Event(), sqlpysim.MetricsCollector())
        runtime.reached = True
        connection = mock.Mock()
        result = sqlpysim.QueryExecutor(connection, runtime=runtime).execute_batch("SELECT 1", 1)
        self.assertTrue(result.cancelled)
        connection.cursor.assert_not_called()

    def test_real_sql_error_is_not_classified_as_deadline_cancellation(self):
        runtime = sqlpysim.RuntimeLimit(1, threading.Event(), sqlpysim.MetricsCollector())
        executor = sqlpysim.QueryExecutor(mock.Mock(), runtime=runtime)
        runtime.reached = True
        self.assertFalse(executor._is_cancelled(Exception("42000: user error mentions HY008")))

    def test_retry_delay_is_interrupted_without_another_login(self):
        config = sqlpysim.ConnectionConfig(retry_count=3, retry_delay=60)
        runtime = sqlpysim.RuntimeLimit(1, threading.Event(), sqlpysim.MetricsCollector())
        with mock.patch.object(sqlpysim, "mssql_connect", side_effect=RuntimeError("login failed")) as connect:
            runtime.start()
            try:
                with self.assertRaises(sqlpysim.RuntimeExpired):
                    sqlpysim.ConnectionManager(config, runtime).connect()
                self.assertEqual(connect.call_count, 1)
            finally:
                runtime.finish()

    def test_normal_completion_stops_timer_without_expiring(self):
        runtime = sqlpysim.RuntimeLimit(60, threading.Event(), sqlpysim.MetricsCollector())
        runtime.start()
        runtime.finish()
        self.assertFalse(runtime.reached)
        self.assertFalse(runtime.thread.is_alive())

    def test_simulator_cancels_active_work_and_finishes_stream_successfully(self):
        cursor = BlockingCursor()
        connection = mock.Mock(cursor=mock.Mock(return_value=cursor))
        config = sqlpysim.WorkloadConfig(
            max_runtime=1, quiet_mode=True, json_output=True, stream_json=True)
        simulator = sqlpysim.WorkloadSimulator(sqlpysim.ConnectionConfig(), config, ["SELECT 1"])
        target = io.StringIO()
        with (mock.patch.object(sqlpysim, "mssql_connect", return_value=connection),
              mock.patch.object(sqlpysim.ConnectionManager, "query_server_edition", return_value="Test"),
              mock.patch.object(sqlpysim.ConnectionManager, "query_server_version", return_value="17.0"),
              mock.patch.object(sqlpysim.output, "write"),
              contextlib.redirect_stdout(target)):
            self.assertTrue(simulator.run())
        self.assertEqual(simulator.metrics.stop_reason, "maxruntime")
        self.assertEqual(simulator.metrics.cancelled_executions, 1)
        self.assertEqual(simulator.metrics.execution_successes, 0)
        self.assertEqual(simulator.metrics.total_errors, 0)
        self.assertFalse(simulator.runtime.thread.is_alive())
        completed = json.loads(target.getvalue().splitlines()[-1])
        started = json.loads(target.getvalue().splitlines()[0])
        self.assertEqual(started["max_runtime_seconds"], 1)
        self.assertEqual(completed["type"], "completed")
        self.assertEqual(completed["status"], "success")
        self.assertEqual(completed["stop_reason"], "maxruntime")
        self.assertEqual(completed["cancelled_executions"], 1)

    def test_help_explains_deadline_and_compatibility(self):
        target = io.StringIO()
        with (mock.patch.object(sys, "argv", ["sqlpysim.py", "--help"]),
              contextlib.redirect_stdout(target),
              self.assertRaises(SystemExit) as stopped):
            sqlpysim.parse_args()
        self.assertEqual(stopped.exception.code, 0)
        help_text = " ".join(target.getvalue().split())
        for detail in ("-maxruntime", "1-86400", "disabled by default",
                       "connections/ramp-up", "duration_seconds", "per-query -t",
                       "Login/cleanup", "1.19.0+", "expiry alone exits 0"):
            self.assertIn(detail, help_text)

    def test_text_configuration_reports_limit_to_stdout_and_output_file(self):
        original_output = sqlpysim.output
        try:
            with tempfile.TemporaryDirectory() as directory:
                for verbose in (False, True):
                    for to_file in (False, True):
                        with self.subTest(verbose=verbose, to_file=to_file):
                            path = pathlib.Path(directory) / "output.txt"
                            arguments = ["sqlpysim.py", "-E", "-Q", "SELECT 1", "-maxruntime", "60"]
                            if verbose:
                                arguments.append("-v")
                            if to_file:
                                arguments.extend(["-o", str(path)])
                            target = io.StringIO()
                            with (mock.patch.object(sys, "argv", arguments),
                                  mock.patch.object(sqlpysim, "_mssql_module", mock.Mock()),
                                  mock.patch.object(sqlpysim.WorkloadSimulator, "run", return_value=True),
                                  contextlib.redirect_stdout(target)):
                                self.assertEqual(sqlpysim.main(), 0)
                            text = path.read_text(encoding="utf-8") if to_file else target.getvalue()
                            self.assertIn("Maximum runtime: 60 seconds", text)
        finally:
            sqlpysim.output = original_output

    def test_verbose_phase_configuration_reports_limit(self):
        simulator = sqlpysim.WorkloadSimulator(
            sqlpysim.ConnectionConfig(), sqlpysim.WorkloadConfig(max_runtime=60), ["SELECT 1"])
        with mock.patch.object(sqlpysim.output, "write") as write:
            simulator._print_verbose_header()
        write.assert_any_call("Maximum runtime: 60 seconds")

    def test_json_reports_stop_reason_and_cancelled_count_only_when_opted_in(self):
        metrics = sqlpysim.MetricsCollector()
        metrics.stop_reason = "maxruntime"
        metrics.cancelled_executions = 2
        for limit in (0, 1):
            target = io.StringIO()
            with contextlib.redirect_stdout(target):
                sqlpysim.print_json_output(
                    sqlpysim.ConnectionConfig(), sqlpysim.WorkloadConfig(max_runtime=limit),
                    ["SELECT 1"], metrics, True)
            payload = json.loads(target.getvalue())
            if limit:
                self.assertEqual(payload["stop_reason"], "maxruntime")
                self.assertEqual(payload["cancelled_executions"], 2)
                self.assertEqual(payload["configuration"]["max_runtime_seconds"], 1)
            else:
                self.assertNotIn("stop_reason", payload)
                self.assertNotIn("cancelled_executions", payload)


if __name__ == "__main__":
    unittest.main()
