#!/usr/bin/env bash
set -Eeuo pipefail

DEFAULT_FOCUSED_REGEX='^(crexx_spaced_source_smoke|inline_cross_file_.*|source_import_.*|interface_.*import.*)$'

build_dir="cmake-build-debugasan"
vm_fixtures=""
vm_suite=""
vm_suite_digest=""
require_vm_packages=0
build_jobs=4
test_jobs=8
test_jobs_set=0
build_targets=()
phase="full"
profile="full"
script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
build_leaks="on"
test_leaks="off"
test_leaks_set=0
regex=""
exclude_regex=""
exclude_regex_file=""
exclude_label=""
ctest_index=""
fixture_exclude_setup=""
fixture_exclude_any=""
log_root=""
tail_lines=80
poll_seconds=30
live_tail=1
stop_on_failure="auto"
active_pid=""
active_name=""
log_dir=""

usage() {
    cat <<'USAGE'
Usage: tools/asan-run.sh [options]

Phases:
  --phase rxvm           From ordinary Ninja Debug, test ASan dispatch, then runtime and LLVM.
  --phase build          Build named targets, or prepare the selected profile.
  --phase full           Prepare and test the selected profile. Broad profiles build ALL
                         and qa-prep; daily, components, owners and rxvm build selected prerequisites.
                         Default test leaks: on.
  --phase ctest          Run selected CTests after the profile's prerequisites.
  --phase focused-lsan   Build focused dependencies, then focused LSan tests.
  --phase rerun-failed   Run ctest --rerun-failed.
  --phase verify-native Verify built native source/object/provider instrumentation.

Options:
  --build-dir DIR        Build directory. Default: cmake-build-debugasan.
  --vm-fixtures DIR      Optional authenticated VM images for --phase rxvm.
  --vm-suite DIR         Optional sealed vm-qual-rxbin-v1 directory verified inside --phase rxvm runtime.
  --vm-suite-digest SHA  Expected SHA-256, required with --vm-suite.
  --require-vm-packages  Require verified VM inputs and skip all ordinary builds.
  --profile PROFILE      full (legacy default), weekly, native, affected, daily, components, owners, or rxvm.
                         components covers the remaining native owners after the RXVM pair.
                         owners requires the exact --regex from qa_owner_asan.crexx. Use build
                         for the ordinary fixture donor and full for its instrumented consumer.
                         Use --phase rxvm for paired RXVM runs. Use --profile rxvm only in its sub-builds.
                         Full/weekly/native/affected reject external-fixture trees.
                         Always pass this explicitly: a bare invocation selects broad full.
  --build-jobs N         Build parallelism. Default: 4.
  --build-target TARGET  Build only this target in --phase build. Repeatable.
  --test-jobs N          CTest parallelism. Default: 8, except focused-lsan defaults to 1.
  --leaks on|off         Set test-phase leak detection. focused-lsan defaults to on.
  --build-leaks on|off   Set build-phase leak detection. Default: on.
  --regex REGEX          CTest -R regex. focused-lsan has a built-in default.
  --exclude-regex REGEX  CTest -E regex for excluding already-covered tests.
  --exclude-regex-file FILE
                         Read CTest -E regex from FILE.
  --exclude-label REGEX  CTest -LE regex for a deliberately separate test lane.
  --ctest-index SPEC     Pass a CTest -I range, e.g. '125,,' to continue from test 125.
  --fixture-exclude-setup REGEX
                         Pass CTest --fixture-exclude-setup. Use after prebuilding fixture targets.
  --fixture-exclude-any REGEX
                         Pass CTest --fixture-exclude-any.
  --log-root DIR         Parent directory for run logs. Default: BUILD_DIR/asan-logs.
                         For --phase rxvm use a directory outside the ordinary
                         build. The default is its sibling BUILD_DIR-asan-logs.
  --tail-lines N         Lines printed on progress/failure. Default: 80.
  --poll-seconds N       Seconds between live tail updates. Default: 30.
  --no-live-tail         Do not print periodic tails while a command runs.
  --stop-on-failure      Stop CTest at the first failing test.
  --keep-going           Do not stop CTest at the first failing test.
  --status RUN_DIR       Show current command and tail current log for a run directory.
  --kill RUN_DIR         Send SIGINT, then SIGTERM if needed, to the current command group.
  -h, --help             Show this help.

Examples:
  tools/asan-run.sh --phase focused-lsan
  tools/asan-run.sh --profile full --phase build --build-target test_highlight_editor_diagnostics
  tools/asan-run.sh --profile daily --phase full --test-jobs 8  # after paired-tree preparation
  tools/asan-run.sh --profile full --phase ctest --regex '^crexx_spaced_source_smoke$' --leaks on
  tools/asan-run.sh --profile full --phase full --leaks on  # explicit broad gate only
USAGE
}

die() {
    echo "asan-run: $*" >&2
    exit 2
}

read_pid() {
    local run_dir=$1
    [[ -f "$run_dir/current.pid" ]] || die "no current.pid in $run_dir"
    tr -d '[:space:]' < "$run_dir/current.pid"
}

status_run() {
    local run_dir=$1
    [[ -d "$run_dir" ]] || die "run directory not found: $run_dir"
    if [[ -L "$run_dir/active" ]]; then run_dir="$run_dir/active"; fi
    echo "run: $run_dir"
    [[ -f "$run_dir/current.name" ]] && echo "current: $(cat "$run_dir/current.name")"
    [[ -f "$run_dir/current.pid" ]] && echo "pid: $(cat "$run_dir/current.pid")"
    if [[ -L "$run_dir/current.log" || -f "$run_dir/current.log" ]]; then
        echo "log: $(readlink -f "$run_dir/current.log" 2>/dev/null || echo "$run_dir/current.log")"
        tail -n "$tail_lines" "$run_dir/current.log" || true
    else
        echo "no current.log"
    fi
}

kill_run() {
    local run_dir=$1
    local pid
    [[ -d "$run_dir" ]] || die "run directory not found: $run_dir"
    if [[ -L "$run_dir/active" ]]; then run_dir="$run_dir/active"; fi
    pid=$(read_pid "$run_dir")
    if ! kill -0 "$pid" 2>/dev/null; then
        echo "process $pid is not running"
        return 0
    fi
    echo "sending SIGINT to process group $pid"
    kill -INT "-$pid" 2>/dev/null || kill -INT "$pid" 2>/dev/null || true
    sleep 3
    if kill -0 "$pid" 2>/dev/null; then
        echo "sending SIGTERM to process group $pid"
        kill -TERM "-$pid" 2>/dev/null || kill -TERM "$pid" 2>/dev/null || true
    fi
}

cleanup_active() {
    local rc=$?
    if [[ -n "${active_pid:-}" ]] && kill -0 "$active_pid" 2>/dev/null; then
        echo "asan-run: stopping $active_name process group $active_pid" >&2
        kill -INT "-$active_pid" 2>/dev/null || kill -INT "$active_pid" 2>/dev/null || true
        sleep 3
        if kill -0 "$active_pid" 2>/dev/null; then
            kill -TERM "-$active_pid" 2>/dev/null || kill -TERM "$active_pid" 2>/dev/null || true
        fi
    fi
    exit "$rc"
}

asan_options_for_leaks() {
    local value=$1
    local detect_leaks
    case "$value" in
        on) detect_leaks=1 ;;
        off) detect_leaks=0 ;;
        *) die "leak setting must be on or off" ;;
    esac

    if [[ -n "${BASE_ASAN_OPTIONS:-}" ]]; then
        printf 'detect_leaks=%s:%s' "$detect_leaks" "$BASE_ASAN_OPTIONS"
    else
        printf 'detect_leaks=%s' "$detect_leaks"
    fi
}

strip_detect_leaks_option() {
    local input=$1
    local output=""
    local part
    local old_ifs=$IFS

    IFS=':'
    for part in $input; do
        if [[ "$part" == detect_leaks=* ]]; then
            continue
        fi
        if [[ -z "$output" ]]; then
            output=$part
        else
            output="$output:$part"
        fi
    done
    IFS=$old_ifs
    printf '%s' "$output"
}

run_logged() {
    local name=$1
    local leaks_value=$2
    local command_asan_options
    command_asan_options=$(asan_options_for_leaks "$leaks_value")
    shift
    shift
    local logfile="$log_dir/$name.log"
    local logfile_abs
    local rc=0
    local monitor_pid=""
    local started_seconds=$SECONDS

    echo "==> $name"
    echo "    log: $logfile"
    {
        printf 'Command:'
        printf ' %q' "$@"
        printf '\n'
        printf 'ASAN_OPTIONS=%s\n\n' "$command_asan_options"
    } > "$logfile"

    if command -v setsid >/dev/null 2>&1; then
        ASAN_OPTIONS="$command_asan_options" setsid "$@" >> "$logfile" 2>&1 &
    else
        ASAN_OPTIONS="$command_asan_options" "$@" >> "$logfile" 2>&1 &
    fi

    active_pid=$!
    active_name=$name
    echo "$active_pid" > "$log_dir/current.pid"
    echo "$name" > "$log_dir/current.name"
    case "$logfile" in
        /*) logfile_abs=$logfile ;;
        *) logfile_abs=$PWD/$logfile ;;
    esac
    ln -sfn "$logfile_abs" "$log_dir/current.log"

    if [[ "$live_tail" -eq 1 ]]; then
        (
            while true; do
                sleep "$poll_seconds"
                echo "==> $name still running; tail -n $tail_lines $logfile"
                tail -n "$tail_lines" "$logfile" || true
            done
        ) &
        monitor_pid=$!
    fi

    if wait "$active_pid"; then
        rc=0
    else
        rc=$?
    fi

    if [[ -n "$monitor_pid" ]]; then
        kill "$monitor_pid" 2>/dev/null || true
        wait "$monitor_pid" 2>/dev/null || true
    fi

    active_pid=""
    active_name=""
    printf '\nElapsed wall seconds: %s\n' "$((SECONDS - started_seconds))" >> "$logfile"

    if [[ "$rc" -ne 0 ]]; then
        echo "==> $name failed with rc $rc"
        tail -n "$tail_lines" "$logfile" || true
        return "$rc"
    fi

    echo "==> $name passed"
    tail -n "$tail_lines" "$logfile" || true
}

run_cmake_build() {
    local name=$1
    shift
    run_logged "$name" "$build_leaks" cmake --build "$build_dir" "$@" --parallel "$build_jobs"
}

run_selected_build() {
    local source_dir
    source_dir=$(bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_policy.crexx" \
        config-home --build-dir "$build_dir")
    if [[ "${1:-}" != configured ]]; then
        run_logged configure "$build_leaks" cmake -S "$source_dir" -B "$build_dir"
    fi
    run_logged preparation-plan "$build_leaks" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_policy.crexx" prep \
        --build-dir "$build_dir" --profile "$profile" --regex "$regex" --output "$log_dir/preparation.json"
    local selected_targets=()
    local target
    while IFS= read -r target; do selected_targets+=("$target"); done < <(
        bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_policy.crexx" \
            prep-targets --input "$log_dir/preparation.json")
    [[ "${#selected_targets[@]}" -gt 0 ]] || die "empty selected prerequisite plan"
    run_cmake_build selected-build --target "${selected_targets[@]}"
    run_logged prepared-prerequisites "$build_leaks" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_policy.crexx" prep \
        --build-dir "$build_dir" --profile "$profile" --regex "$regex" --verify-plan "$log_dir/preparation.json" \
        --output "$build_dir/.qa-$profile-preparation.json"
}

read_first_line() {
    local file=$1 out=""
    if [[ -f "$file" && ! -L "$file" ]]; then
        IFS= read -r out < "$file" || true
    fi
    printf '%s' "${out%$'\r'}"
}

exec_rexx_qa_fixtures() {
    local host_prefix=$1 helper_dir=$2
    shift 2
    local exe_ext="" hash_rel="bin/providers/rx_hash.rxplugin"
    if [[ -f "$host_prefix/bin/rxbvm.exe" ]]; then exe_ext=".exe"; fi
    if [[ ! -f "$host_prefix/$hash_rel" && -f "$host_prefix/bin/rx_hash.rxplugin" ]]; then
        hash_rel="bin/rx_hash.rxplugin"
    fi
    "$host_prefix/bin/rxbvm${exe_ext}" --no-autoload \
        "$helper_dir/qa_fixtures.rxbin" \
        "$helper_dir/qa_common.rxbin" \
        "$helper_dir/qa_plan.rxbin" \
        "$host_prefix/bin/library.rxbin" \
        "$host_prefix/bin/rxfs.rxplugin" \
        "$host_prefix/$hash_rel" \
        -a "$@"
}

run_logged_rexx_qa_fixtures() {
    local step_name=$1 leaks_val=$2 host_prefix=$3 helper_dir=$4
    shift 4
    local exe_ext="" hash_rel="bin/providers/rx_hash.rxplugin"
    if [[ -f "$host_prefix/bin/rxbvm.exe" ]]; then exe_ext=".exe"; fi
    if [[ ! -f "$host_prefix/$hash_rel" && -f "$host_prefix/bin/rx_hash.rxplugin" ]]; then
        hash_rel="bin/rx_hash.rxplugin"
    fi
    run_logged "$step_name" "$leaks_val" "$host_prefix/bin/rxbvm${exe_ext}" --no-autoload \
        "$helper_dir/qa_fixtures.rxbin" \
        "$helper_dir/qa_common.rxbin" \
        "$helper_dir/qa_plan.rxbin" \
        "$host_prefix/bin/library.rxbin" \
        "$host_prefix/bin/rxfs.rxplugin" \
        "$host_prefix/$hash_rel" \
        -a "$@"
}

run_rxvm_pair() {
    local donor root mode bootstrap donor_err trusted_helpers helper_dir fixtures hash_rel
    donor=$build_dir
    root=$log_dir_abs
    bootstrap=$(read_first_line "$donor/CMakeFiles/qa-bootstrap-dir.txt")
    donor_err=$(read_first_line "$donor/CMakeFiles/qa-vm-donor-error.txt")
    trusted_helpers="$donor/CMakeFiles/qa-trusted-helpers"

    [[ -z "$donor_err" && ! -e "$donor/.crexx-external-fixtures-used" && ! -L "$donor/.crexx-external-fixtures-used" ]] ||
        die "${donor_err:-a fixture donor must use its original producers}"

    if [[ "$require_vm_packages" -ne 0 ]]; then
        [[ -n "$vm_fixtures" && -n "$bootstrap" && -f "$trusted_helpers/qa_fixtures.rxbin" ]] ||
            die "verified bootstrap, libraries and VM fixtures required"
    fi

    if [[ -n "$vm_fixtures" && -n "$bootstrap" && -f "$trusted_helpers/qa_fixtures.rxbin" ]]; then
        # Verify bootstrap.manifest, composed package receipt, and all 4 prebuilt Rexx
        # helpers using the previously verified host launcher and donor-local bytecode
        # BEFORE rxbvm opens or executes any restored bytecode from $vm_fixtures.
        exec_rexx_qa_fixtures "$bootstrap" "$trusted_helpers" \
            verify-vm-packages --build-dir "$donor" --fixtures "$vm_fixtures"
        helper_dir="$vm_fixtures/qa-fixture-validator"
        run_logged_rexx_qa_fixtures ordinary-check "$build_leaks" "$bootstrap" "$helper_dir" \
            check-vm-donor --build-dir "$donor" --repo "$script_dir/.."
        run_logged ordinary-configure "$build_leaks" cmake -S "$script_dir/.." -B "$donor"
        bootstrap=$(read_first_line "$donor/CMakeFiles/qa-bootstrap-dir.txt")
        exec_rexx_qa_fixtures "$bootstrap" "$donor/CMakeFiles/qa-trusted-helpers" \
            verify-vm-packages --build-dir "$donor" --fixtures "$vm_fixtures"
        local stage_extra=()
        if [[ "$require_vm_packages" -ne 0 ]]; then stage_extra+=(--require); fi
        run_logged_rexx_qa_fixtures stage-vm "$build_leaks" "$bootstrap" "$helper_dir" \
            stage-vm --build-dir "$donor" --output "$root/vm-inputs" --fixtures "$vm_fixtures" \
            --repo "$script_dir/.." "${stage_extra[@]}"
    elif [[ -n "$vm_fixtures" ]]; then
        [[ -f "$vm_fixtures/fixtures.json" && ! -L "$vm_fixtures/fixtures.json" ]] ||
            die "missing or invalid fixtures.json in $vm_fixtures"
    fi

    if [[ -f "$root/vm-inputs/qa-fixtures.json" ]]; then
        fixtures="$root/vm-inputs"
        echo "Using verified VM package inputs. No ordinary producer build."
    else
        [[ "$require_vm_packages" -eq 0 ]] || die "verified bootstrap, libraries and VM fixtures required"
        run_logged ordinary-configure "$build_leaks" cmake -S "$script_dir/.." -B "$donor"
        donor_err=$(read_first_line "$donor/CMakeFiles/qa-vm-donor-error.txt")
        [[ -z "$donor_err" ]] || die "$donor_err"
        bootstrap=$(read_first_line "$donor/CMakeFiles/qa-bootstrap-dir.txt")
        fixtures="$donor"
        run_cmake_build ordinary-inputs --target qa-rxvm-inputs
        if [[ -z "$bootstrap" ]]; then
            bootstrap="$root/host"
            run_logged bootstrap "$build_leaks" cmake --install "$donor" --component bootstrap --prefix "$bootstrap"
        fi
        helper_dir="$donor/qa-fixture-validator"
        run_logged_rexx_qa_fixtures ordinary-check "$build_leaks" "$bootstrap" "$helper_dir" \
            check-vm-donor --build-dir "$donor" --repo "$script_dir/.."
        hash_rel="bin/providers/rx_hash.rxplugin"
        if [[ ! -f "$bootstrap/$hash_rel" && -f "$bootstrap/bin/rx_hash.rxplugin" ]]; then
            hash_rel="bin/rx_hash.rxplugin"
        fi
        local exe_ext=""
        if [[ -f "$bootstrap/bin/rxbvm.exe" ]]; then exe_ext=".exe"; fi
        run_logged seal "$build_leaks" "$bootstrap/bin/rxbvm${exe_ext}" --no-autoload \
            "$helper_dir/sanitizer_fixture_integrity.rxbin" "$helper_dir/qa_common.rxbin" \
            "$bootstrap/bin/library.rxbin" "$bootstrap/bin/rxfs.rxplugin" "$bootstrap/$hash_rel" \
            -a seal --build-dir "$donor"
    fi

    phase=full
    export CREXX_QA_PHASE="$phase"
    for mode in counts runtime; do
        build_dir="$root/$mode"
        log_dir="$root/$mode-logs"
        log_dir_abs="$log_dir"
        mkdir -p "$log_dir"
        ln -sfn "$log_dir" "$root/active"
        run_logged_rexx_qa_fixtures configure-vm "$build_leaks" "$bootstrap" "$helper_dir" \
            configure-vm --build-dir "$donor" --output "$build_dir" --bootstrap "$bootstrap" \
            --mode "$mode" --fixtures "$fixtures" --repo "$script_dir/.."
        run_selected_build configured
        verify_native native-closure "$build_leaks"
        run_ctest ctest
        if [[ "$mode" == runtime && -n "$vm_suite" ]]; then
            run_cmake_build vm-suite-prerequisites --target fs _hash rxpa-contract llrxascataloggen
            run_logged vm-suite "$test_leaks" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/../scripts/qa_vm_suite.crexx" \
                verify --input "$vm_suite" --digest "$vm_suite_digest" --build "$build_dir" --test-forge --test-jit
        fi
        verify_native native-closure-after-tests "$test_leaks"
        qualify_ctest
    done
    log_dir="$root"
    log_dir_abs="$root"
    if [[ "$bootstrap" == "$root/host" && -x "$donor/bin/rxbvm" ]]; then
        run_logged cleanup-rxvm "$build_leaks" \
            "$donor/bin/rxbvm" --no-autoload \
            "$donor/qa-fixture-validator/qa_fixtures.rxbin" \
            "$donor/qa-fixture-validator/qa_common.rxbin" \
            "$donor/qa-fixture-validator/qa_plan.rxbin" \
            "$donor/stage0/rxfnsb/stage0/library.rxbin" \
            "$donor/bin/rxfs.rxplugin" \
            "$donor/bin/rx_hash.rxplugin" \
            -a clean-rxvm-root --root "$root"
    else
        run_logged_rexx_qa_fixtures cleanup-rxvm "$build_leaks" "$bootstrap" "$helper_dir" \
            clean-rxvm-root --root "$root"
    fi
}

verify_native() {
    if [[ "$profile" == rxvm ]]; then
        run_logged "$1" "$2" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_fixture_integrity.crexx" native --build-dir "$build_dir" --vm-only
    elif [[ "$profile" == owners ]]; then
        run_logged "$1" "$2" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_fixture_integrity.crexx" native --build-dir "$build_dir" \
            --owner-plan "$build_dir/.qa-owners-preparation.json"
    else
        run_logged "$1" "$2" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_fixture_integrity.crexx" native --build-dir "$build_dir" --if-sanitized
    fi
}

run_ctest() {
    local name=$1
    shift
    # Builds can regenerate CTest registration. Resolve fixture closure only
    # after that regeneration, never from the pre-build inventory.
    local effective_exclude="$exclude_regex"
    local effective_regex
    effective_regex=$(bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_policy.crexx" include --profile "$profile" --build-dir "$build_dir" --regex "$regex")
    local args=(--test-dir "$build_dir" --output-on-failure --no-tests=error)
    if [[ "$stop_on_failure" -eq 1 ]]; then
        args+=(--stop-on-failure)
    fi
    if [[ -n "$effective_regex" ]]; then
        args+=(-R "$effective_regex")
    fi
    if [[ -n "$effective_exclude" ]]; then
        args+=(-E "$effective_exclude")
    fi
    if [[ -n "$exclude_label" ]]; then
        args+=(-LE "$exclude_label")
    fi
    if [[ -n "$ctest_index" ]]; then
        args+=(-I "$ctest_index")
    fi
    if [[ -n "$fixture_exclude_setup" ]]; then
        args+=(--fixture-exclude-setup "$fixture_exclude_setup")
    fi
    if [[ -n "$fixture_exclude_any" ]]; then
        args+=(--fixture-exclude-any "$fixture_exclude_any")
    fi
    args+=(--parallel "$test_jobs")
    run_logged fixture-validation "$test_leaks" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_fixture_integrity.crexx" \
        validate --build-dir "$build_dir" --artifacts
    local selection_args=(inventory --build-dir "$build_dir" --profile "$profile"
        --output "$log_dir/selection.json")
    if [[ "$phase" == full && "$profile" =~ ^(daily|components|owners|rxvm)$ ]]; then
        selection_args+=(--preparation-plan "$build_dir/.qa-$profile-preparation.json")
    fi
    if [[ "$profile" == owners ]]; then selection_args+=(--regex "$regex"); fi
    selection_args+=(-- "${args[@]}" "$@")
    run_logged selection "$test_leaks" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_policy.crexx" "${selection_args[@]}"
    run_logged "$name" "$test_leaks" ctest "${args[@]}" \
        --output-junit "$log_dir_abs/ctest.xml" "$@"
    if [[ "$phase" != "full" ]]; then qualify_ctest; fi
}

qualify_ctest() {
    run_logged qualification "$test_leaks" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_policy.crexx" \
        complete --build-dir "$build_dir" --selection "$log_dir/selection.json" \
        --junit "$log_dir/ctest.xml" --output "$log_dir/result.json"
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --build-dir) build_dir=${2:?}; shift 2 ;;
        --vm-fixtures) vm_fixtures=${2:?}; shift 2 ;;
        --vm-suite) vm_suite=${2:?}; shift 2 ;;
        --vm-suite-digest) vm_suite_digest=${2:?}; shift 2 ;;
        --require-vm-packages) require_vm_packages=1; shift ;;
        --build-jobs) build_jobs=${2:?}; shift 2 ;;
        --build-target) build_targets+=("${2:?}"); shift 2 ;;
        --test-jobs) test_jobs=${2:?}; test_jobs_set=1; shift 2 ;;
        --phase) phase=${2:?}; shift 2 ;;
        --profile) profile=${2:?}; shift 2 ;;
        --leaks) test_leaks=${2:?}; test_leaks_set=1; shift 2 ;;
        --build-leaks) build_leaks=${2:?}; shift 2 ;;
        --regex) regex=${2:?}; shift 2 ;;
        --exclude-regex) exclude_regex=${2:?}; shift 2 ;;
        --exclude-regex-file) exclude_regex_file=${2:?}; shift 2 ;;
        --exclude-label) exclude_label=${2:?}; shift 2 ;;
        --ctest-index) ctest_index=${2:?}; shift 2 ;;
        --fixture-exclude-setup) fixture_exclude_setup=${2:?}; shift 2 ;;
        --fixture-exclude-any) fixture_exclude_any=${2:?}; shift 2 ;;
        --log-root) log_root=${2:?}; shift 2 ;;
        --tail-lines) tail_lines=${2:?}; shift 2 ;;
        --poll-seconds) poll_seconds=${2:?}; shift 2 ;;
        --no-live-tail) live_tail=0; shift ;;
        --stop-on-failure) stop_on_failure=1; shift ;;
        --keep-going) stop_on_failure=0; shift ;;
        --status) status_run "${2:?}"; exit 0 ;;
        --kill) kill_run "${2:?}"; exit 0 ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown option: $1" ;;
    esac
done

case "$phase" in
    rxvm|build|full|ctest|focused-lsan|rerun-failed|verify-native) ;;
    *) die "unknown phase: $phase" ;;
esac
if [[ "$phase" != rxvm && ( -n "$vm_fixtures" || -n "$vm_suite" || "$require_vm_packages" -eq 1 ) ]]; then
    die "VM package controls require --phase rxvm"
fi
if [[ -n "$vm_suite" || -n "$vm_suite_digest" ]]; then
    [[ -n "$vm_suite" && "$vm_suite_digest" =~ ^[0-9a-f]{64}$ ]] ||
        die "--vm-suite and --vm-suite-digest (64 lowercase hex digits) are required together"
    [[ -d "$vm_suite" ]] || die "VM suite directory not found: $vm_suite"
    vm_suite=$(cd -- "$vm_suite" && pwd -P)
fi
if [[ "$phase" == rxvm ]]; then
    profile=rxvm
    if [[ "$(uname -s)" == Darwin ]]; then
        build_leaks=off
        test_leaks=off
    else
        build_leaks=on
        test_leaks=on
    fi
fi
case "$profile" in
    full|weekly|native|affected)
        if [[ -f "$build_dir/.crexx-external-fixtures-used" ]]; then
            die "$profile requires a fresh original-producer tree; this tree has used external fixtures"
        fi
        ;;
    owners)
        [[ "$phase" == build || "$phase" == full ]] || die "owners requires --phase build or full"
        [[ -n "$regex" ]] || die "owners requires the planner's exact --regex"
        [[ "${#build_targets[@]}" -eq 0 && -z "$exclude_regex$exclude_regex_file$exclude_label$ctest_index$fixture_exclude_setup$fixture_exclude_any" ]] ||
            die "owners cannot override planned targets or tests"
        ;;
    daily|components|rxvm) ;;
    *) die "unknown profile: $profile" ;;
esac
if [[ "${#build_targets[@]}" -gt 0 && "$phase" != "build" ]]; then
    die "--build-target is only valid with --phase build"
fi

if [[ "$phase" == "focused-lsan" ]]; then
    if [[ "$test_leaks_set" -eq 0 ]]; then test_leaks="on"; fi
    if [[ "$test_jobs_set" -eq 0 ]]; then test_jobs=1; fi
    if [[ -z "$regex" ]]; then regex="$DEFAULT_FOCUSED_REGEX"; fi
fi
if [[ "$phase" == "full" && "$test_leaks_set" -eq 0 ]]; then
    test_leaks="on"
fi

case "$build_leaks" in on|off) ;; *) die "--build-leaks must be on or off" ;; esac
case "$test_leaks" in on|off) ;; *) die "--leaks must be on or off" ;; esac
if [[ "$stop_on_failure" == "auto" ]]; then
    if [[ "$test_leaks" == "on" ]]; then
        stop_on_failure=1
    else
        stop_on_failure=0
    fi
fi
BASE_ASAN_OPTIONS=$(strip_detect_leaks_option "${ASAN_OPTIONS:-}")
export CREXX_QA_BUILD_LEAKS="$build_leaks" CREXX_QA_PHASE="$phase"
if [[ -n "$exclude_regex_file" ]]; then
    [[ -f "$exclude_regex_file" ]] || die "exclude regex file not found: $exclude_regex_file"
    exclude_regex=$(tr -d '\n' < "$exclude_regex_file")
fi
if [[ -n "$exclude_label" ]]; then
    exclude_label="(^performance-measurement$)|($exclude_label)"
else
    exclude_label='^performance-measurement$'
fi

if [[ "$phase" == rxvm ]]; then
    # The run directory also contains the instrumented builds. Resolve aliases
    # before choosing a sibling and before passing build paths to CMake.
    build_dir=$(cd -- "$build_dir" && pwd -P)
    log_root=${log_root:-"$build_dir-asan-logs"}
    mkdir -p "$log_root"
    log_root=$(cd -- "$log_root" && pwd -P)
    if [[ "$log_root/" == "$build_dir/"* ]]; then
        die "RXVM --log-root must be outside the ordinary build"
    fi
else
    log_root=${log_root:-"$build_dir/asan-logs"}
    mkdir -p "$log_root"
fi
timestamp=$(date +%Y%m%d-%H%M%S)
log_dir=$(mktemp -d "$log_root/$timestamp-$phase.XXXXXX")
log_dir_abs=$(cd "$log_dir" && pwd)
ln -sfn "$log_dir_abs" "$log_root/latest"

cat > "$log_dir/run.env" <<EOF
phase=$phase
profile=$profile
build_dir=$build_dir
build_jobs=$build_jobs
test_jobs=$test_jobs
build_leaks=$build_leaks
test_leaks=$test_leaks
stop_on_failure=$stop_on_failure
regex=$regex
exclude_regex=$exclude_regex
exclude_regex_file=$exclude_regex_file
exclude_label=$exclude_label
ctest_index=$ctest_index
fixture_exclude_setup=$fixture_exclude_setup
fixture_exclude_any=$fixture_exclude_any
base_asan_options=$BASE_ASAN_OPTIONS
EOF
if [[ "${#build_targets[@]}" -gt 0 ]]; then
    {
        printf 'build_targets='
        printf ' %q' "${build_targets[@]}"
        printf '\n'
    } >> "$log_dir/run.env"
fi

echo "ASan run directory: $log_dir"
trap cleanup_active INT TERM

case "$phase" in
    rxvm) run_rxvm_pair ;;
    build)
        if [[ "${#build_targets[@]}" -gt 0 ]]; then
            run_cmake_build build --target "${build_targets[@]}"
        elif [[ "$profile" =~ ^(daily|components|owners|rxvm)$ ]]; then
            run_selected_build
        else
            run_cmake_build build
        fi
        ;;
    full)
        if [[ "$profile" =~ ^(daily|components|owners|rxvm)$ ]]; then
            run_selected_build
        else
            run_cmake_build build
            run_cmake_build qa-prep --target qa-prep
        fi
        verify_native native-closure "$build_leaks"
        run_ctest ctest
        verify_native native-closure-after-tests "$test_leaks"
        qualify_ctest
        ;;
    ctest)
        run_ctest ctest
        ;;
    focused-lsan)
        run_cmake_build focused-build --target rxc rxdas crexx qa-prep-linked-opt-runtime \
            fs_static _platform_static _treemap_static _llist_static _keyaccess_static id_static
        run_ctest focused-lsan
        ;;
    rerun-failed)
        run_ctest rerun-failed --rerun-failed
        ;;
    verify-native)
        run_logged native-closure "$build_leaks" bash "$script_dir/../scripts/crexx-qa.sh" "$script_dir/sanitizer_fixture_integrity.crexx" native --build-dir "$build_dir"
        ;;
esac

echo "ASan run complete: $log_dir"
