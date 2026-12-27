#!/usr/bin/env bash
# Only fork tags contribute a version. Before the first, use the short
# commit ID so CI can still build a matching AAR and Ivy descriptor.
set -euo pipefail
cd "$(dirname "$0")/.."
git describe --tags --always --dirty --match 'v[0-9]*.[0-9]*.[0-9]*'
