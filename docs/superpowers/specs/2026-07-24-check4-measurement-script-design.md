# Checkpoint 4 Measurement Script Design

## Goal

Create one commented Bash script at `check4/check4_measure.sh` that guides a
student through the Checkpoint 4 Internet-path measurement workflow. The script
must collect reproducible data, compute the required statistics, generate the
required plot inputs and plots, and create a report scaffold without pretending
to automate the student's interpretation of the results.

The script must preserve all existing files in `check4/`.

## User Interface

Running the script without arguments opens an interactive menu:

```text
请输入要测试的主机名或 IP：
> baidu.com

请选择操作：
1. 短时间测试
2. 路由测量
3. 长期测量
4. 数据分析
5. 吞吐量实验
6. 生成图表
7. 执行完整流程
```

The target prompt accepts:

- a hostname such as `baidu.com`;
- an IPv4 address;
- an HTTP or HTTPS URL, from which the script extracts the hostname.

The normalized target is validated before it is passed to external commands.
Every target expansion is quoted. Invalid or empty input fails with a clear
message.

The same operations remain available non-interactively:

```bash
./check4/check4_measure.sh --target baidu.com short
./check4/check4_measure.sh --target baidu.com path
./check4/check4_measure.sh --target baidu.com long
./check4/check4_measure.sh --target baidu.com analyze
./check4/check4_measure.sh --target baidu.com throughput
./check4/check4_measure.sh --target baidu.com plots
./check4/check4_measure.sh --target baidu.com all
```

Additional options configure the output directory, long-run request count,
ping interval, and dry-run behavior. Running without a selected operation never
starts a long measurement implicitly.

## Output Layout

Each collection run creates a unique timestamped directory:

```text
check4/results/<normalized-target>/<YYYY-MM-DD_HH-MM-SS>/
├── metadata.txt
├── short-ping.txt
├── traceroute.txt
├── tracepath.txt
├── mtr.txt
├── long-ping.txt
├── samples.tsv
├── summary.tsv
├── loss-runs.tsv
├── autocorrelation.tsv
├── rtt-cdf.tsv
├── rtt-adjacent.tsv
├── throughput/
├── plots/
└── report.md
```

The script records the most recent run directory for each target so later
`analyze` and `plots` commands can find it. The user can override that choice
with `--run-dir`. Existing files are never silently overwritten.

A target registry under `check4/results/targets.tsv` records each normalized
target and its latest run. The script warns when fewer than three distinct
targets have been measured because the assignment requires comparison across at
least three paths.

## Operations

### `short`

Record the date, kernel, interface addresses, route table, DNS results, selected
route, and a short timestamped IPv4 ping. This operation validates that the
target is reachable and that the local `ping` output format is parseable.

### `path`

Run `traceroute`, `tracepath`, and report-mode `mtr` when each command is
available. Missing optional commands produce warnings and do not invalidate the
other measurements. The raw output is retained for manual geographic and ISP
interpretation.

### `long`

Run timestamped IPv4 ping with configurable count and interval. Defaults are
18,000 requests at a 0.2-second interval, approximately one hour. Before the
measurement starts, print the target, request count, interval, estimated
duration, and destination directory, then require interactive confirmation.
Non-interactive use requires `--yes`. Interrupting the measurement preserves
the partial raw data.

### `analyze`

Parse successful replies into `samples.tsv` with columns for Unix timestamp,
sequence number, and RTT in milliseconds. Use the configured request count and
observed sequence numbers to represent missing replies as losses.

Produce:

- sent, received, lost, delivery rate, and loss rate;
- minimum, mean, and maximum RTT;
- longest consecutive-success and consecutive-loss runs;
- conditional success and loss probabilities for offsets `-10` through `10`;
- sorted RTT CDF data;
- adjacent successful RTT pairs;
- a machine-readable summary table.

The analyzer validates that at least one reply was parsed and reports an
actionable error if the platform's `ping` format is unsupported.

### `throughput`

Run short experiments over a configurable matrix of payload sizes and request
intervals, with each individual experiment limited to a short duration. Record
offered request rate, offered data rate, received replies, reply data rate,
delivery rate, and elapsed time. Payload size defaults never exceed 1,400
bytes. The output supports the assignment's offered-rate versus reply-rate
plot.

### `plots`

When `gnuplot` is available, generate:

- RTT versus actual time;
- RTT CDF;
- adjacent RTT scatter plot;
- conditional success/loss probability versus offset;
- offered data rate versus reply data rate.

When `gnuplot` is unavailable, retain every TSV input and print the exact
missing dependency instead of failing the completed analysis.

### `all`

Run `short`, `path`, `long`, `analyze`, `throughput`, and `plots` in order. The
long-measurement confirmation remains mandatory unless `--yes` was supplied.

## Report Scaffold

Create `report.md` in each run directory with sections for:

- experiment environment and methodology;
- target and route description;
- delivery and loss statistics;
- burst-loss interpretation;
- RTT timeline, range, CDF, and adjacent-sample interpretation;
- throughput results;
- comparison with the other measured paths;
- unexpected observations;
- collaboration and AI-assistance disclosure.

The script inserts measured values and relative plot paths. Geographic route
interpretation, causal explanations, and cross-path conclusions remain clearly
marked as student analysis. The script does not invent those conclusions.

## Safety and Error Handling

- Use `#!/usr/bin/env bash` and `set -Eeuo pipefail`.
- Prefix functions with `fct_`, quote all expansions, and use `printf`.
- Do not install packages, modify system configuration, or terminate unrelated
  processes.
- Network commands run only after the user explicitly chooses an operation.
- `--dry-run` prints commands without network access or result-file creation.
- Check required commands before each operation and distinguish required from
  optional dependencies.
- Trap `INT`, `TERM`, `ERR`, and `EXIT` to preserve partial data and print the
  active output directory.
- Avoid shell evaluation of target input and reject characters outside the
  supported hostname, IPv4, and URL forms.

## Verification

Verification must not contact real external hosts. It consists of:

1. `bash -n` syntax validation.
2. `shellcheck` through the repository skill wrapper when available.
3. `--help` and `--version` smoke tests.
4. `--dry-run` tests for every operation.
5. Analyzer tests against committed or temporary synthetic ping fixtures that
   contain successes, isolated losses, burst losses, duplicate replies, and RTT
   values below 1 ms.
6. Assertions that analysis produces the expected delivery rate, run lengths,
   conditional probabilities, RTT statistics, and plot-input files.
7. A check that pre-existing files in `check4/` remain unchanged.

Real `ping`, `traceroute`, `mtr`, and throughput runs are left to the user after
the script passes static and fixture-based verification.

## Non-goals

- Automatically selecting three academically interesting paths.
- Inferring geographic locations or network operators as facts.
- Explaining the cause of measured delay or loss without user analysis.
- Installing `mtr`, `traceroute`, `gnuplot`, or other system packages.
- Automatically submitting or converting the report to PDF.

## Acceptance Criteria

- The script can be used interactively or non-interactively.
- It supports arbitrary validated targets and organizes runs without overwrite.
- It covers all Checkpoint 4 collection, numerical-analysis, and plot-generation
  requirements described above.
- It warns when fewer than three targets are represented.
- It produces a report scaffold while keeping interpretive conclusions manual.
- Static, lint, dry-run, and fixture-based tests pass without outbound network
  access.
- Existing `check4/` measurements remain untouched.
