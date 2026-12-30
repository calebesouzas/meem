#!/bin/env sh
cargo build && cgdb -d rust-gdb ./target/debug/meem
