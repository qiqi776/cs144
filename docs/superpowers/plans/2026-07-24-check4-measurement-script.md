# Checkpoint 4 Measurement Script Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build an interactive and scriptable Bash workflow that collects, analyzes, plots, and documents all Checkpoint 4 Internet-path measurements without overwriting existing data.

**Architecture:** `check4/check4_measure.sh` is the only user-facing program. It dispatches subcommands to small `fct_` functions, writes every run below `check4/results/`, and supports a dry-run mode that performs no network or result-file writes. A Bash test runner uses fake commands and synthetic ping logs to verify CLI behavior and statistics without outbound traffic.

**Tech Stack:** Bash 5, POSIX command-line tools (`awk`, `sed`, `sort`), Linux `ping`, optional `traceroute`, `tracepath`, `mtr`, and `gnuplot`, ShellCheck.

---

## File Structure

- Create `check4/check4_measure.sh`: CLI, interactive menu, collection, analysis, plots, and report generation.
- Create `check4/README.md`: usage, dependencies, output layout, and safe operating notes.
- Create `check4/tests/fixtures/ping-with-loss.txt`: deterministic timestamped ping data with isolated and burst losses.
- Create `check4/tests/test_check4_measure.sh`: offline assertions, fake network commands, and preservation checks.
- Preserve existing `check4/baidu-300.txt`, `check4/metadata.txt`, `check4/mtr.txt`, `check4/short.txt`, and `check4/traceroute.txt` unchanged.

### Task 1: CLI Skeleton and Target Normalization

**Files:**
- Create: `check4/check4_measure.sh`
- Create: `check4/tests/test_check4_measure.sh`

- [ ] **Step 1: Write failing CLI tests**

Create a test runner that snapshots pre-existing files, invokes the script, and defines reusable assertions:

```bash
#!/usr/bin/env bash
set -Eeuo pipefail

readonly TEST_DIR="$(cd "${BASH_SOURCE[0]%/*}" && pwd -P)"
readonly CHECK4_DIR="$(cd "${TEST_DIR}/.." && pwd -P)"
readonly SCRIPT="${CHECK4_DIR}/check4_measure.sh"

fct_fail() {
	printf 'FAIL: %s\n' "$1" >&2
	exit 1
}

fct_assert_contains() {
	local haystack="$1"
	local needle="$2"
	[[ "${haystack}" == *"${needle}"* ]] || fct_fail "missing text: ${needle}"
}

fct_main() {
	local output
	output="$("${SCRIPT}" --help)"
	fct_assert_contains "${output}" "short"
	fct_assert_contains "${output}" "throughput"

	output="$("${SCRIPT}" --target 'https://baidu.com/path' --dry-run short)"
	fct_assert_contains "${output}" "target=baidu.com"

	if "${SCRIPT}" --target 'bad;host' --dry-run short >/dev/null 2>&1; then
		fct_fail "unsafe target was accepted"
	fi
}

fct_main "$@"
```

- [ ] **Step 2: Run the test to verify it fails**

Run:

```bash
bash check4/tests/test_check4_measure.sh
```

Expected: failure because `check4/check4_measure.sh` does not exist.

- [ ] **Step 3: Implement strict-mode CLI parsing and interactive selection**

Create the script with:

```bash
#!/usr/bin/env bash
set -Eeuo pipefail

readonly SCRIPT_VERSION="1.0.0"
readonly SCRIPT_PATH="${BASH_SOURCE[0]}"
readonly SCRIPT_NAME="${SCRIPT_PATH##*/}"

fct_get_script_dir() {
	local source="${SCRIPT_PATH}"
	local dir="${source%/*}"
	[[ "${dir}" == "${source}" ]] && dir="."
	(cd "${dir}" >/dev/null 2>&1 && pwd -P)
}

SCRIPT_DIR="$(fct_get_script_dir)"
readonly SCRIPT_DIR
RESULTS_ROOT="${SCRIPT_DIR}/results"
TARGET=""
COMMAND=""
RUN_DIR=""
LONG_COUNT=18000
PING_INTERVAL="0.2"
ASSUME_YES=0
DRY_RUN=0

fct_normalize_target() {
	local input="$1"
	input="${input#http://}"
	input="${input#https://}"
	input="${input%%/*}"
	input="${input%%:*}"

	[[ -n "${input}" ]] || return 1
	[[ "${input}" =~ ^([A-Za-z0-9]([A-Za-z0-9.-]*[A-Za-z0-9])?|([0-9]{1,3}\.){3}[0-9]{1,3})$ ]] || return 1
	printf '%s\n' "${input}"
}
```

Add `fct_usage`, `fct_parse_arguments`, `fct_prompt_target`, `fct_prompt_command`, and `fct_main`. Support `--target`, `--run-dir`, `--count`, `--interval`, `--yes`, `--dry-run`, `--help`, and `--version`. Accepted commands are `short`, `path`, `long`, `analyze`, `throughput`, `plots`, and `all`. With no command, prompt for a target and menu selection; with no TTY, fail instead of blocking.

- [ ] **Step 4: Run CLI tests and syntax validation**

Run:

```bash
bash -n check4/check4_measure.sh
bash check4/tests/test_check4_measure.sh
```

Expected: both commands exit zero, and dry-run output contains `target=baidu.com`.

- [ ] **Step 5: Commit the CLI skeleton**

```bash
git add check4/check4_measure.sh check4/tests/test_check4_measure.sh
git commit -m "feat: add check4 measurement CLI"
```

### Task 2: Run Directories and Measurement Collection

**Files:**
- Modify: `check4/check4_measure.sh`
- Modify: `check4/tests/test_check4_measure.sh`

- [ ] **Step 1: Extend tests with fake collection commands**

Inside the test runner, create a temporary fake-bin directory and prepend it to `PATH`:

```bash
local temp_dir
temp_dir="$(mktemp -d)"
trap 'rm -rf "${temp_dir}"' EXIT
mkdir -p "${temp_dir}/bin" "${temp_dir}/results"

for command in ping traceroute tracepath mtr getent ip uname date; do
	cat >"${temp_dir}/bin/${command}" <<'FAKE'
#!/usr/bin/env bash
printf '%s %s\n' "${0##*/}" "$*"
FAKE
	chmod +x "${temp_dir}/bin/${command}"
done

PATH="${temp_dir}/bin:${PATH}" \
	"${SCRIPT}" --target baidu.com --output-root "${temp_dir}/results" --yes short

find "${temp_dir}/results/baidu.com" -name metadata.txt -print -quit | grep -q . \
	|| fct_fail "metadata.txt was not created"
```

Also assert that dry-run leaves an empty output root.

- [ ] **Step 2: Run the test to verify collection behavior fails**

Run:

```bash
bash check4/tests/test_check4_measure.sh
```

Expected: failure because `--output-root` and collection functions are not implemented.

- [ ] **Step 3: Implement run creation and command wrappers**

Add:

```bash
fct_require_command() {
	command -v "$1" >/dev/null 2>&1 || {
		printf 'ERROR: required command not found: %s\n' "$1" >&2
		return 1
	}
}

fct_run() {
	if (( DRY_RUN )); then
		printf 'DRY-RUN:'
		printf ' %q' "$@"
		printf '\n'
		return 0
	fi
	"$@"
}

fct_create_run_dir() {
	local timestamp
	timestamp="$(date '+%Y-%m-%d_%H-%M-%S')"
	RUN_DIR="${RESULTS_ROOT}/${TARGET}/${timestamp}"
	(( DRY_RUN )) || mkdir -p "${RUN_DIR}"
}
```

Implement `fct_collect_metadata`, `fct_measure_short`, and `fct_measure_path`. Required commands fail clearly; missing `traceroute`, `tracepath`, or `mtr` produce warnings. Write raw outputs only inside `RUN_DIR`. Add an atomic target-registry update using a temporary file under `RESULTS_ROOT`.

- [ ] **Step 4: Implement guarded long measurement**

Add duration calculation and confirmation:

```bash
fct_confirm_long_measurement() {
	local estimated_seconds
	estimated_seconds="$(awk -v count="${LONG_COUNT}" -v interval="${PING_INTERVAL}" 'BEGIN { printf "%.0f", count * interval }')"
	printf 'Target: %s\nRequests: %s\nInterval: %ss\nEstimated duration: %ss\n' \
		"${TARGET}" "${LONG_COUNT}" "${PING_INTERVAL}" "${estimated_seconds}"

	(( ASSUME_YES )) && return 0
	[[ -t 0 ]] || return 1
	local answer
	read -r -p 'Start long measurement? [y/N] ' answer
	[[ "${answer}" =~ ^[Yy]$ ]]
}
```

`fct_measure_long` runs `ping -4 -D -n -i "${PING_INTERVAL}" -c "${LONG_COUNT}" "${TARGET}"`, tees output to `long-ping.txt`, and preserves partial output on interruption.

- [ ] **Step 5: Run collection tests**

```bash
bash -n check4/check4_measure.sh
bash check4/tests/test_check4_measure.sh
```

Expected: zero exit status; fake commands are invoked, dry-run creates no results, and existing top-level `check4/*.txt` files remain unchanged.

- [ ] **Step 6: Commit collection support**

```bash
git add check4/check4_measure.sh check4/tests/test_check4_measure.sh
git commit -m "feat: collect checkpoint 4 path measurements"
```

### Task 3: Offline Ping Analysis

**Files:**
- Create: `check4/tests/fixtures/ping-with-loss.txt`
- Modify: `check4/check4_measure.sh`
- Modify: `check4/tests/test_check4_measure.sh`

- [ ] **Step 1: Add a deterministic ping fixture**

Create a ten-request fixture whose successful replies are sequences `1, 2, 4, 7, 8, 9, 10`:

```text
[1000.000000] 64 bytes from 203.0.113.1: icmp_seq=1 ttl=50 time=10.0 ms
[1000.200000] 64 bytes from 203.0.113.1: icmp_seq=2 ttl=50 time=12.0 ms
[1000.600000] 64 bytes from 203.0.113.1: icmp_seq=4 ttl=50 time=8.0 ms
[1001.200000] 64 bytes from 203.0.113.1: icmp_seq=7 ttl=50 time=15.0 ms
[1001.400000] 64 bytes from 203.0.113.1: icmp_seq=8 ttl=50 time=9.0 ms
[1001.600000] 64 bytes from 203.0.113.1: icmp_seq=9 ttl=50 time=11.0 ms
[1001.800000] 64 bytes from 203.0.113.1: icmp_seq=10 ttl=50 time<1 ms
10 packets transmitted, 7 received, 30% packet loss, time 2000ms
```

Expected statistics are sent `10`, received `7`, lost `3`, delivery rate `0.7`, longest success run `4`, longest loss run `2`, minimum RTT represented as `1`, mean RTT `9.428571`, and maximum RTT `15`.

- [ ] **Step 2: Add failing analysis assertions**

Invoke analysis with an explicit run directory containing the fixture as `long-ping.txt`, then assert:

```bash
fct_assert_contains "$(cat "${run_dir}/summary.tsv")" $'delivery_rate\t0.700000'
fct_assert_contains "$(cat "${run_dir}/summary.tsv")" $'max_success_run\t4'
fct_assert_contains "$(cat "${run_dir}/summary.tsv")" $'max_loss_run\t2'
[[ "$(wc -l <"${run_dir}/autocorrelation.tsv")" -eq 21 ]] \
	|| fct_fail "autocorrelation must contain 21 offsets"
[[ "$(wc -l <"${run_dir}/rtt-adjacent.tsv")" -eq 6 ]] \
	|| fct_fail "adjacent RTT file has wrong size"
```

- [ ] **Step 3: Run the tests and verify analysis fails**

```bash
bash check4/tests/test_check4_measure.sh
```

Expected: failure because `analyze` does not yet produce the required TSV files.

- [ ] **Step 4: Implement parser and summary generation**

Implement `fct_extract_samples` with `sed -E`, normalizing `time<1` to `1`, and de-duplicating repeated sequence numbers. Implement `fct_write_summary` with `awk` arrays keyed by sequence number. Derive sent count from the ping summary when present, otherwise use `--count`, and reject a zero-reply input.

Write `summary.tsv` as key/value rows and `loss-runs.tsv` as one row per contiguous success or loss run. Ensure missing trailing replies are counted using the transmitted count, not only the highest successful sequence.

- [ ] **Step 5: Implement analysis datasets**

Add functions that produce:

```text
autocorrelation.tsv: offset, p_success_given_success, p_loss_given_loss
rtt-cdf.tsv: rtt_ms, cumulative_probability
rtt-adjacent.tsv: rtt_n_ms, rtt_n_plus_1_ms
```

For autocorrelation, iterate offsets `-10` through `10` and only include `(N, N+k)` pairs inside the transmitted sequence range. For adjacent RTT pairs, include only adjacent successful rows in observation order.

- [ ] **Step 6: Run analysis tests**

```bash
bash -n check4/check4_measure.sh
bash check4/tests/test_check4_measure.sh
```

Expected: all fixture statistics and dataset-size assertions pass without network access.

- [ ] **Step 7: Commit analysis support**

```bash
git add check4/check4_measure.sh check4/tests/test_check4_measure.sh check4/tests/fixtures/ping-with-loss.txt
git commit -m "feat: analyze checkpoint 4 ping measurements"
```

### Task 4: Throughput, Plots, and Report Scaffold

**Files:**
- Modify: `check4/check4_measure.sh`
- Modify: `check4/tests/test_check4_measure.sh`

- [ ] **Step 1: Add failing dry-run assertions**

Verify that throughput dry-run includes payload sizes `64`, `256`, `512`, `1000`, and `1400`, includes at least three request intervals, and never emits a payload above `1400`. Verify plots dry-run names all five PNG outputs. Verify report generation includes the collaboration disclosure heading.

- [ ] **Step 2: Run tests and verify missing features fail**

```bash
bash check4/tests/test_check4_measure.sh
```

Expected: failure because throughput, plots, and report generation are incomplete.

- [ ] **Step 3: Implement bounded throughput matrix**

Implement nested loops over default payload sizes:

```bash
readonly DEFAULT_THROUGHPUT_SIZES=(64 256 512 1000 1400)
readonly DEFAULT_THROUGHPUT_INTERVALS=(1 0.2 0.1)
readonly THROUGHPUT_COUNT=10
```

For every pair, run a short timestamped ping and write its raw log. Produce `throughput/summary.tsv` with:

```text
payload_bytes interval_seconds offered_packets_per_second offered_bytes_per_second received duration_seconds reply_bytes_per_second delivery_rate
```

Compute offered and reply rates from actual configured values and observed timestamps. Continue to the next matrix entry when one experiment receives no replies, recording zero delivery.

- [ ] **Step 4: Implement gnuplot generation**

Generate temporary gnuplot command files under `RUN_DIR/plots` and execute them only when `gnuplot` exists. Produce:

```text
plots/rtt-timeline.png
plots/rtt-cdf.png
plots/rtt-adjacent.png
plots/loss-autocorrelation.png
plots/throughput.png
```

Use epoch timestamps for the time plot, labeled axes and units, grid lines, and separate legends for the two autocorrelation series. Missing `gnuplot` is a warning, not an analysis failure.

- [ ] **Step 5: Implement report generation and target warning**

Generate `report.md` with measured values read from `summary.tsv`, relative plot links, methodology fields, and explicit prompts such as:

```markdown
## Route Interpretation

Student analysis required: explain the likely cities, countries, and network operators represented by the recorded path. Distinguish evidence from inference.
```

Generate parallel sections for burst loss, RTT behavior, throughput, cross-path comparison, unexpected observations, collaboration, and AI assistance. Count unique targets in `results/targets.tsv` and warn below three.

- [ ] **Step 6: Run feature tests**

```bash
bash -n check4/check4_measure.sh
bash check4/tests/test_check4_measure.sh
```

Expected: all offline tests pass; no `ping`, `traceroute`, `mtr`, or DNS request reaches the network.

- [ ] **Step 7: Commit completed workflow**

```bash
git add check4/check4_measure.sh check4/tests/test_check4_measure.sh
git commit -m "feat: complete checkpoint 4 measurement workflow"
```

### Task 5: Documentation and Final Verification

**Files:**
- Create: `check4/README.md`
- Modify: `check4/tests/test_check4_measure.sh`

- [ ] **Step 1: Write operator documentation**

Document:

```text
./check4_measure.sh
./check4_measure.sh --target baidu.com short
./check4_measure.sh --target baidu.com --yes --count 18000 --interval 0.2 long
RUN_DIR="$(find results/baidu.com -mindepth 1 -maxdepth 1 -type d | sort | tail -n 1)"
./check4_measure.sh --target baidu.com --run-dir "${RUN_DIR}" analyze
./check4_measure.sh --target baidu.com --run-dir "${RUN_DIR}" plots
./check4_measure.sh --target baidu.com throughput
```

Explain required commands, optional plotting and path tools, output layout, the three-target requirement, network courtesy, and which report sections require human interpretation.

- [ ] **Step 2: Record and verify preservation hashes**

At test startup and shutdown, hash every pre-existing top-level `check4/*.txt` file with `sha256sum` and assert the lists are identical. Exclude files created under the test's temporary output root.

- [ ] **Step 3: Run syntax and offline behavior tests**

```bash
bash -n check4/check4_measure.sh
bash check4/tests/test_check4_measure.sh
```

Expected: both commands exit zero.

- [ ] **Step 4: Run ShellCheck through the skill wrapper**

```bash
"${CODEX_HOME:-$HOME/.codex}/skills/writing-bash-scripts/scripts/run_shellck.sh" \
  check4/check4_measure.sh check4/tests/test_check4_measure.sh
```

Expected: no ShellCheck errors. If ShellCheck is unavailable, report that limitation and retain the successful `bash -n` evidence.

- [ ] **Step 5: Exercise every dry-run operation**

```bash
for operation in short path long analyze throughput plots all; do
  ./check4/check4_measure.sh --target baidu.com --dry-run --yes "${operation}"
done
```

Expected: every operation exits zero, prints its intended commands, creates no `check4/results` files, and performs no outbound network operations.

- [ ] **Step 6: Review the final diff and repository state**

```bash
git diff --check
git status --short -uall
git diff -- check4/check4_measure.sh check4/README.md check4/tests
```

Expected: no whitespace errors; only the planned script, README, fixtures, and tests are implementation changes. The user's existing untracked measurement files remain unmodified and untracked.

- [ ] **Step 7: Commit documentation and verification**

```bash
git add check4/README.md check4/tests/test_check4_measure.sh
git commit -m "docs: document checkpoint 4 measurement workflow"
```
