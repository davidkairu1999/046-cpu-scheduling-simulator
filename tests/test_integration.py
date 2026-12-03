"""Real CLI executions with bounded, owned synthetic workload files."""
from __future__ import annotations

import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BINARY = Path(os.environ.get("SCHED_BIN", ROOT / "build/sched-sim")).resolve()
WORKLOAD = "A 0 5\nB 1 3\nC 2 1\n"


def decode(output: str) -> tuple[list[tuple[str, int, int]], dict[str, dict[str, int]], dict[str, str]]:
    intervals, jobs, cpu = [], {}, {}
    for line in output.splitlines():
        fields = line.split("\t")
        if fields[0] == "RUN":
            intervals.append((fields[1], int(fields[2]), int(fields[3])))
        elif fields[0] == "IDLE":
            intervals.append(("IDLE", int(fields[1]), int(fields[2])))
        elif fields[0] == "JOB":
            jobs[fields[1]] = {key: int(value) for key, value in (field.split("=", 1) for field in fields[2:])}
        elif fields[0] == "CPU":
            cpu = dict(field.split("=", 1) for field in fields[1:])
    return intervals, jobs, cpu


class SchedulerIntegration(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory(prefix="p100-scheduler-")
        self.addCleanup(self.temp.cleanup)
        self.scratch = Path(self.temp.name).resolve()

    def simulate(self, workload: str | bytes, algorithm: str = "fcfs", quantum: str = "2") -> subprocess.CompletedProcess[str]:
        fixture = self.scratch / "workload.txt"
        fixture.write_bytes(workload.encode() if isinstance(workload, str) else workload)
        arguments = [str(BINARY), algorithm, str(fixture)]
        if algorithm == "rr":
            arguments.append(quantum)
        return subprocess.run(arguments, cwd=self.scratch, capture_output=True, text=True, timeout=5)

    def test_fcfs_hand_schedule_and_metrics(self) -> None:
        result = self.simulate(WORKLOAD)
        self.assertEqual(result.returncode, 0, result.stderr)
        intervals, jobs, cpu = decode(result.stdout)
        self.assertEqual(intervals, [("A", 0, 5), ("B", 5, 8), ("C", 8, 9)])
        self.assertEqual(jobs["B"], {"completion": 8, "turnaround": 7, "waiting": 4, "response": 4, "first_start": 5})
        self.assertEqual(cpu, {"busy": "9", "elapsed": "9", "utilization": "100.00%"})

    def test_sjf_hand_schedule(self) -> None:
        result = self.simulate(WORKLOAD, "sjf")
        self.assertEqual(result.returncode, 0, result.stderr)
        intervals, jobs, _ = decode(result.stdout)
        self.assertEqual(intervals, [("A", 0, 5), ("C", 5, 6), ("B", 6, 9)])
        self.assertEqual(jobs["B"]["waiting"], 5)

    def test_round_robin_hand_schedule(self) -> None:
        result = self.simulate(WORKLOAD, "rr", "2")
        self.assertEqual(result.returncode, 0, result.stderr)
        intervals, jobs, _ = decode(result.stdout)
        self.assertEqual(intervals, [("A", 0, 2), ("B", 2, 4), ("C", 4, 5), ("A", 5, 7), ("B", 7, 8), ("A", 8, 9)])
        self.assertEqual(jobs["A"]["completion"], 9)
        self.assertEqual(jobs["C"]["response"], 2)

    def test_initial_and_middle_idle_intervals(self) -> None:
        result = self.simulate("late 8 1\nearly 2 2\n")
        self.assertEqual(result.returncode, 0, result.stderr)
        intervals, _, cpu = decode(result.stdout)
        self.assertEqual(intervals, [("IDLE", 0, 2), ("early", 2, 4), ("IDLE", 4, 8), ("late", 8, 9)])
        self.assertEqual(cpu["utilization"], "33.33%")

    def test_quantum_boundary_arrival_precedes_requeue(self) -> None:
        result = self.simulate("A 0 4\nB 2 1\n", "rr", "2")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(decode(result.stdout)[0], [("A", 0, 2), ("B", 2, 3), ("A", 3, 5)])

    def test_ties_follow_input_order_not_id_order(self) -> None:
        result = self.simulate("z 0 2\na 0 2\n")
        self.assertEqual(result.returncode, 0, result.stderr)
        intervals, jobs, _ = decode(result.stdout)
        self.assertEqual(intervals, [("z", 0, 2), ("a", 2, 4)])
        self.assertEqual(list(jobs), ["z", "a"])

    def test_stdin_and_final_line_without_newline(self) -> None:
        result = subprocess.run([str(BINARY), "fcfs", "-"], input="\nP 3 2", cwd=self.scratch, capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(decode(result.stdout)[0], [("IDLE", 0, 3), ("P", 3, 5)])

    def test_invalid_manifest_is_rejected_before_output(self) -> None:
        invalid = ["", "P 0 1\nP 1 2\n", "P -1 2\n", "P 0 0\n", "P 0 1 extra\n", "bad.id 0 1\n", "P 18446744073709551616 1\n"]
        for workload in invalid:
            with self.subTest(workload=workload):
                result = self.simulate(workload)
                self.assertEqual(result.returncode, 2)
                self.assertEqual(result.stdout, "")
                self.assertIn("INVALID", result.stderr)

    def test_nul_control_and_oversized_lines_rejected(self) -> None:
        for workload in [b"P 0 1\x00ignored\n", b"P 0 1\x01\n", b"P 0 1" + b" " * 129 + b"\n"]:
            with self.subTest(workload=workload):
                result = self.simulate(workload)
                self.assertEqual(result.returncode, 2)
                self.assertEqual(result.stdout, "")

    def test_job_and_line_limits(self) -> None:
        result = self.simulate("".join(f"P{index} 0 1\n" for index in range(65)))
        self.assertEqual(result.returncode, 2)
        self.assertEqual(result.stdout, "")
        result = self.simulate("\n" * 257)
        self.assertEqual(result.returncode, 1)
        self.assertIn("LIMIT", result.stderr)

    def test_oversized_open_stdin_is_rejected_without_waiting_for_eof(self) -> None:
        process = subprocess.Popen([str(BINARY), "fcfs", "-"], cwd=self.scratch,
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                   stderr=subprocess.PIPE)
        try:
            assert process.stdin is not None
            process.stdin.write(b"x" * 129)
            process.stdin.flush()
            # Intentionally leave stdin open: bounded rejection must not drain forever.
            self.assertEqual(process.wait(timeout=3), 2)
            assert process.stdout is not None and process.stderr is not None
            self.assertEqual(process.stdout.read(), b"")
            self.assertIn(b"INVALID", process.stderr.read())
        finally:
            if process.poll() is None:
                process.kill()
            process.wait(timeout=3)
            for stream in [process.stdin, process.stdout, process.stderr]:
                if stream is not None:
                    stream.close()

    def test_overflow_and_dispatch_limit(self) -> None:
        result = self.simulate("P 18446744073709551615 1\n")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, "")
        self.assertIn("OVERFLOW", result.stderr)
        result = self.simulate("P 1 100000\n", "rr", "1")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, "")
        self.assertIn("LIMIT", result.stderr)

    def test_invalid_cli_and_quantum(self) -> None:
        fixture = self.scratch / "workload.txt"
        fixture.write_text(WORKLOAD)
        for arguments in [[], ["srtf", str(fixture)], ["rr", str(fixture)], ["rr", str(fixture), "0"], ["rr", str(fixture), "-1"], ["fcfs", str(fixture), "2"]]:
            with self.subTest(arguments=arguments):
                result = subprocess.run([str(BINARY), *arguments], cwd=self.scratch, capture_output=True, text=True, timeout=5)
                self.assertEqual(result.returncode, 2)
                self.assertTrue(result.stderr)

    def test_missing_manifest(self) -> None:
        result = subprocess.run([str(BINARY), "fcfs", str(self.scratch / "absent")], cwd=self.scratch, capture_output=True, text=True, timeout=5)
        self.assertNotEqual(result.returncode, 0)
        self.assertTrue(result.stderr)

    def test_named_directory_symlink_and_fifo_are_rejected(self) -> None:
        regular = self.scratch / "regular.txt"
        regular.write_text(WORKLOAD)
        directory = self.scratch / "directory"
        directory.mkdir()
        link = self.scratch / "link"
        link.symlink_to(regular)
        unsafe = [directory, link]
        if hasattr(os, "mkfifo"):
            fifo = self.scratch / "fifo"
            os.mkfifo(fifo)
            unsafe.append(fifo)
        for fixture in unsafe:
            with self.subTest(fixture=fixture.name):
                result = subprocess.run([str(BINARY), "fcfs", str(fixture)], cwd=self.scratch,
                                        capture_output=True, text=True, timeout=5)
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stdout, "")
                self.assertTrue(result.stderr)
        self.assertEqual(regular.read_text(), WORKLOAD)
        self.assertTrue(link.is_symlink())

    def test_deterministic_output_and_unchanged_fixture(self) -> None:
        outputs = []
        for _ in range(3):
            result = self.simulate(WORKLOAD, "rr", "2")
            self.assertEqual(result.returncode, 0, result.stderr)
            outputs.append(result.stdout)
            self.assertEqual((self.scratch / "workload.txt").read_text(), WORKLOAD)
        self.assertEqual(len(set(outputs)), 1)

    def test_help_and_real_demo(self) -> None:
        help_result = subprocess.run([str(BINARY), "--help"], cwd=self.scratch, capture_output=True, text=True, timeout=5)
        self.assertEqual(help_result.returncode, 0)
        self.assertIn("fcfs", help_result.stdout.lower())
        demo = subprocess.run([str(BINARY), "--demo"], cwd=self.scratch, capture_output=True, text=True, timeout=5)
        self.assertEqual(demo.returncode, 0, demo.stderr)
        for algorithm in ["FCFS", "SJF", "RR"]:
            self.assertIn("ALGORITHM\t" + algorithm, demo.stdout)


if __name__ == "__main__":
    unittest.main()
