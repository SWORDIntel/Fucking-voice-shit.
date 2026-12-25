#!/usr/bin/env python3
"""Timestamp flushed transcribe-cli --batch-jsonl records from stdin (one CLI process)."""
import json
import sys
import time

start = prev = time.monotonic()
for line in sys.stdin:
    now = time.monotonic()
    record = json.loads(line)
    if record.get('type') != 'batch_header' and 'text' not in record:
        raise ValueError(f'missing transcript: {record}')
    record.update(interval_ms=round((now-prev)*1000), elapsed_ms=round((now-start)*1000))
    print(json.dumps(record), flush=True)
    prev = now
