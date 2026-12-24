"""Exercise the configured command on a new graph and the native parcel snapshot."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile


def run(command, *args, fails=False):
    done = subprocess.run([str(command), *map(str, args)], capture_output=True, text=True, timeout=90)
    if fails:
        assert done.returncode and "error" in json.loads(done.stderr), done
        return
    if done.returncode:
        raise AssertionError(f"{args[0]} failed: {done.stderr}")
    return json.loads(done.stdout)


def load(path):
    return json.loads(path.read_text(encoding="utf-8"))


def check(cli, examples, slice_root):
    catalog = run(cli, "discover")
    assert {"render", "scan", "inspect", "assess", "branch", "compare", "replay", "improve"} <= catalog["commands"].keys()
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        source, task = examples / "print-proof.json", examples / "print-proof-task.json"
        original = source.read_bytes()
        out = work / "press"
        result = run(cli, "improve", source, task, out, "--profile", slice_root / "profiles/reading-graph.json")
        assert result["baseline_value_pt"] == 0 and abs(result["selected_value_pt"] - 28.8) < 1e-4, result
        assert result["selected_index"] > 0 and result["available_candidates"] <= 16
        chosen = out / "selected"
        saved_reading = load(chosen / "reading.json")
        assert saved_reading["checks"] and (chosen / saved_reading["inputs"]["svg"]).is_file()
        before, after = (load(folder / "diagram.json") for folder in (out / "baseline", chosen))
        assert before["nodes"] == after["nodes"]
        a = {e["id"]: e for e in after["edges"]}
        assert [(a[k]["target"], a[k]["target_port"]) for k in ("copy-release", "art-release")] == [
            ("release","copy-in"), ("release","art-in")]
        for k in ("art-archive", "release-press"):
            assert a[k]["path"] == next(e["path"] for e in before["edges"] if e["id"] == k)
        assert source.read_bytes() == original
        # Replay after relocating the whole result and erasing its temporary candidate workspace.
        moved = work / "relocated"
        out.rename(moved)
        run(cli, "replay", moved / "selected/replay.json", work / "replayed")
        again = load(work / "replayed/diagram.json")
        assert again["nodes"] == after["nodes"] and again["edges"] == after["edges"]
        run(cli, "improve", source, task, moved, fails=True)

        task_spec = load(task)
        task_spec["candidates"] = [{"edits":[{"op":"rebind","id":"copy-release","target_port":"absent"}]},
                                   {"edits":[], "layout":"reroute"}]
        custom = work / "custom.json"
        custom.write_text(json.dumps(task_spec))
        kept = run(cli, "improve", source, custom, work / "kept", "--limit", "1")
        assert kept["selected_index"] == 0 and len(kept["candidates"]) == 1 and kept["candidates"][0]["error"]
        run(cli, "improve", source, custom, work / "oversized", "--limit","17", fails=True)
        del task_spec["candidates"][0]
        custom.write_text(json.dumps(task_spec))
        tie = run(cli, "improve", source, custom, work / "tie")
        assert tie["selected_index"] == 0 and tie["candidates"][0]["value_pt"] == 0

        parcel = run(cli, "improve", slice_root / "parcel/ports.json", examples / "parcel-ledger-task.json",
                     work / "parcel")
        assert abs(parcel["baseline_value_pt"] - 699.8) < 0.01, parcel
        assert len(parcel["candidates"]) == 3 and any("value_pt" in trial for trial in parcel["candidates"])
        assert parcel["selected_value_pt"] <= parcel["baseline_value_pt"] and (work / "parcel/selected/trace.svg").exists()
        assert len(parcel["baseline_protected_lengths_pt"]) == 1
        for trial in parcel["candidates"]:
            if "error" not in trial:
                assert "dispatch-ledger" in trial["protected_lengths_pt"]
    print("RXDIAGRAM_IMPROVEMENT_OK")


if __name__ == "__main__":
    check(*map(Path, sys.argv[1:]))
