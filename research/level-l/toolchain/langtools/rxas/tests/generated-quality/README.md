# Paired generated-code quality control

`rrxas_generated_quality_rxbvm` sends both programs through the maintained
worker with `shared all`, then links the physical level-0 images and checks
their complete output. The two-target branch in the hand program skips the
extra branch on both Boolean outcomes and preserves the alternate ingress.
The hand loop combines its increment and backedge. The check requires those
shapes in the hand image and reports what the source path emits, including
when it reaches the hand shape.

From the checkout root, set `worker` and `codec` to the worker and codec from
the frozen research cohort. Use absolute paths for the matching prepared tool
build (`tools`), ordinary Release VM build (`release`), profiling VM build
(`profile`) and a private working directory (`scratch`). `KEEP_OUTPUT` writes
the paired image manifest beside the linked images.

```sh
cmake -DVM="$release/bin/rxbvm" -DWORKER="$worker" -DPROVIDER="$codec" \
  -DRXLINK="$tools/bin/rxlink" -DRXDAS="$tools/bin/rxdas" \
  -DWORK="$scratch" -DKEEP_OUTPUT=ON \
  -P research/level-l/toolchain/langtools/rxas/tests/check-generated-quality.cmake
```

Pass the reported manifest to the existing evidence runner. It measures the
linked programs after assembly and link preparation. Ordinary VM subprocess
startup is included in its elapsed samples. RXVM counts and RXSEQ use separate
invocations. The fixture checks output and code shape independently of elapsed
time. Remove the temporary workspace after reviewing the evidence.

```sh
# Set manifest to the path printed by the check. Prepare the existing driver once.
repo=$PWD
(
  cd "$scratch" || exit 1
  "$tools/bin/rxc" -i "$tools/bin" -o quality-runner "$repo/performance/tools/run_evidence_bundle.crexx" &&
    "$tools/bin/rxas" -o quality-runner quality-runner.rxas
)
"$release/bin/rxbvm" --no-autoload --provider-path "$tools/bin/providers" \
  "$scratch/quality-runner.rxbin" "$tools/bin/library.rxbin" -a \
  --manifest "$manifest" --output-dir "$scratch/evidence" \
  --release-build "$release" --profile-build "$profile" \
  --vm rxbvm --profile-mode counts
```
