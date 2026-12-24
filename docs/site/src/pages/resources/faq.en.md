+++
title = "FAQ"
summary = "Short answers to the usual questions about xstyle."
section = "resources"
order = 3
keywords = "faq questions r34 configuration file windows exit status libutils rules off"
+++

## Is there a configuration file? {#config}

Yes: a [`.xconfig`](page:suppression#xconfig) at the root of the project (TOML) gives the default of the flags and the rules ignored by path, the [`.xignore`](page:suppression#xignore) files skip paths or ignore rules there. The [environment variables](page:suppression#environment) and the command line win over it; the exceptions of one line go in [comments in the code](page:suppression#comments).

## What is R34, and how do I hide it? {#r34}

A mandatory reminder, never counted. `--r34`, `XSTYLE_R34=1`, a file `R34.md`, or `34` / `r34` in a checked file hide it. [Details](page:severities#mandatory).

## Why are the libutils rules off? {#libutils}

They need libutils installed **and** used by the project (`find_package(utils)`, `utils::utils` or `utils.hpp`). `--libutils on` forces them. [Details](page:libutils-rules#when).

## Why does a run exit with 1 when I only see minor issues? {#exit}

`-s` only hides issues. The exit status follows `--fail-on` (default: any issue). [Details](page:severities#scale).

## Does it work on Windows? {#windows}

Yes, since v1.7.3: [a setup or a zip](page:getting-started#windows), besides the Linux packages (RPM, DEB, Arch).

## How do I check only my changes? {#changes}

`xstyle --diff` (since `HEAD`), `--diff-ref main`, or `--staged`. [Details](page:git-and-ci#diff).
