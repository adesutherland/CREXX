"""Check exclusive sample attribution using a small macOS call graph."""

from collections import Counter
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from sample_report import summarize


SAMPLE = """Process:         rxbvm_jit [42]
Call graph:
    13 Thread_1   DispatchQueue_1: com.apple.main-thread  (serial)
      13 vm  (in rxbvm_jit) + 4  [0x5004]
        6 ???  (in <unknown binary>)  [0x1000]
        + 2 helper  (in rxbvm_jit) + 8  [0x5108]
        2 ???  (in <unknown binary>)  [0x201f]
        1 ???  (in <unknown binary>)  [0x1001,0x2001]
        1 ???  (in <unknown binary>)  [0x2020]
        1 ???  (in <unknown binary>)  [0x2041]
    4 Thread_2
      4 ???  (in <unknown binary>)  [0x1000]

Sort by top of stack, same collapsed (when >= 5):
        99 ???  (in <unknown binary>)  [0x1000]
"""
CODE_MAP = """1000 30 rxvm_method_pc_386_pid_42
2000 20 rxvm_caller_pc_741_pid_42
2020 18 rxvm_procedure_216.1_group_741_pid_42
2040 20 rxvm_stack_167_group_741_pid_42
3000 18 rxvm_fused_pc_712_pid_42
"""


class SampleReportTest(unittest.TestCase):
    def test_exclusive_counts_and_invalid_pairs(self):
        calls = Counter()
        pid, total, native, remaining = summarize(SAMPLE, CODE_MAP, calls)
        self.assertEqual(calls, {("rxvm_method_pc_386_pid_42", 0): 2})
        self.assertEqual((pid, total), (42, 13))
        self.assertEqual(native, {
            "rxvm_method_pc_386_pid_42": 4,
            "rxvm_caller_pc_741_pid_42": 2,
            "rxvm_procedure_216.1_group_741_pid_42": 1,
            "rxvm_stack_167_group_741_pid_42": 1,
            "rxvm_fused_pc_712_pid_42": 0,
        })
        self.assertEqual(remaining, {
            "vm (in rxbvm_jit)": 2,
            "helper (in rxbvm_jit)": 2,
            "??? (in <unknown binary>)": 1,
        })
        for sample, code_map, reason in (
            (SAMPLE, CODE_MAP.replace("pid_42", "pid_43"), "differs from sample PID"),
            (SAMPLE, CODE_MAP.replace("2000 20", "1010 20"), "overlapping code ranges"),
            (SAMPLE.replace("+ 2 helper", "+ 7 helper"), CODE_MAP, "child counts exceed"),
        ):
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, reason):
                summarize(sample, code_map)


if __name__ == "__main__":
    unittest.main()
