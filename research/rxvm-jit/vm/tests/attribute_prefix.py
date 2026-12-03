"""Check attribute identity and prove coverage of the unmodified Bounce workload."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import compare_modes, execute, require, same_execution


def check_fixture(args, scratch, env):
    result, sites, cold = compare_modes("attribute_prefix", args, scratch, env, hot_threshold=1)
    require(result.returncode == 0 and result.stdout.startswith("PASS: attribute binding"), result)
    require(set(sites) == {"main", "extraentry"}, sites)
    primary = sites["main"]
    expected = {"decision": "compiled", "region_kind": "attribute-prefix",
                "entries": "4", "attribute_links": "2", "around_exits": "1",
                "guards": "1", "native_iterations": "0"}
    require(all(primary[key] == value for key, value in expected.items()), primary)
    refused = sites["extraentry"]
    require(refused["reason"] == "external-interior-entry" and refused["entries"] == "0" and
            refused["blocked_target_pc"] == refused["attribute_pc"], refused)
    require(all(row["decision"] == "cold" for row in cold.values()), cold)


def check_bounce(args, scratch, env):
    stock, jit, image, library = args
    workload = [image, library, "-a", "1"]
    control = execute([stock, *workload], env)
    require(control.returncode == 0 and "repetitions=1 result=1331" in control.stdout and
            "PASS: AWFY Bounce" in control.stdout, control)
    path = scratch / "bounce.csv"
    settings = dict(env, CREXX_RXVM_JIT="1", CREXX_RXVM_JIT_PROFILE=str(path),
                    CREXX_RXVM_JIT_HOT_THRESHOLD="32")
    same_execution(control, execute([jit, *workload], settings))
    with path.open(newline="") as stream:
        sites = [row for row in csv.DictReader(stream)
                 if row["region_kind"] == "attribute-prefix" and row["compiled"] == "1"
                 and row["procedure"].endswith(".bouncebenchmark.run")]
    require(len(sites) == 1, sites)
    row = sites[0]
    # Each of the 50 sweeps takes 100 backedges. The 32nd reaches threshold.
    # The last entry in every sweep takes the loop exit instead of a ball.
    backedges = 50 * 100
    entries = backedges - (32 - 1)
    require(int(row["taken_backedges"]) == backedges and int(row["entries"]) == entries and
            int(row["attribute_links"]) == entries - 50 and row["around_exits"] == "50" and
            row["native_iterations"] == row["guards"] == "0", row)


if __name__ == "__main__":
    mode = {"fixture": check_fixture, "bounce": check_bounce}[sys.argv[1]]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm attribute ") as directory:
        mode(sys.argv[2:], Path(directory), env)
