#!/usr/bin/env python3
"""Measure the HTTP latency of a BSB-LAN endpoint (e.g. /JL).

Sends --count GET requests, one every --interval seconds (a slow reply delays
the next request, there is no catch-up burst). The latency of a request is the
time from opening the request to the end of the body read.

Prints min, p50, p95, p99 and max over successful (2xx) requests, and the
number of failures (non-2xx status or exception). With --csv, writes one row
per request: index, start epoch, latency in ms, status code or error.

Example:
  measure_http_latency.py --url http://bsb-lan/JL --user User --password Password
"""

import argparse
import base64
import csv
import math
import sys
import time
import urllib.error
import urllib.request


def percentile(sorted_values, p):
    """Nearest-rank percentile of an ascending list."""
    rank = max(1, math.ceil(p / 100 * len(sorted_values)))
    return sorted_values[rank - 1]


def fetch(url, headers, timeout):
    """Return (latency_ms, status_or_error, ok)."""
    request = urllib.request.Request(url, headers=headers)
    start = time.perf_counter()
    try:
        with urllib.request.urlopen(request, timeout=timeout) as response:
            response.read()
            status = response.status
    except urllib.error.HTTPError as e:
        status = e.code
        try:
            e.read()
        except Exception:  # a broken error body must not abort the run
            pass
    except Exception as e:  # timeouts, refused connections, resets...
        latency_ms = (time.perf_counter() - start) * 1000
        return latency_ms, "%s: %s" % (type(e).__name__, e), False
    latency_ms = (time.perf_counter() - start) * 1000
    return latency_ms, status, 200 <= status < 300


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--url", required=True)
    parser.add_argument("--user")
    parser.add_argument("--password")
    parser.add_argument("--count", type=int, default=300)
    parser.add_argument("--interval", type=float, default=1.0,
                        help="seconds between request starts (default: 1.0)")
    parser.add_argument("--timeout", type=float, default=60,
                        help="socket timeout in seconds (default: 60)")
    parser.add_argument("--csv", metavar="FILE")
    args = parser.parse_args()
    if (args.user is None) != (args.password is None):
        parser.error("--user and --password go together")

    headers = {}
    if args.user is not None:
        # Sent up front: urllib's auth handler would first wait for a 401.
        token = base64.b64encode(
            ("%s:%s" % (args.user, args.password)).encode()).decode()
        headers["Authorization"] = "Basic " + token

    csv_file = open(args.csv, "w", newline="") if args.csv else None
    writer = csv.writer(csv_file) if csv_file else None
    if writer:
        writer.writerow(["index", "start_epoch", "latency_ms", "status"])

    latencies = []
    failures = 0
    done = 0
    next_start = time.monotonic()
    try:
        for i in range(args.count):
            delay = next_start - time.monotonic()
            if delay > 0:
                time.sleep(delay)
            next_start = time.monotonic() + args.interval
            start_epoch = time.time()
            latency_ms, status, ok = fetch(args.url, headers, args.timeout)
            done += 1
            if ok:
                latencies.append(latency_ms)
            else:
                failures += 1
                print("request %d failed after %.1f ms: %s"
                      % (i, latency_ms, status), file=sys.stderr)
            if writer:
                writer.writerow([i, "%.3f" % start_epoch,
                                 "%.1f" % latency_ms, status])
                csv_file.flush()
    except KeyboardInterrupt:
        print("interrupted", file=sys.stderr)
    finally:
        if csv_file:
            csv_file.close()

    print("requests: %d, successes: %d, failures: %d"
          % (done, len(latencies), failures))
    if latencies:
        latencies.sort()
        print("latency ms (successes): min %.1f  p50 %.1f  p95 %.1f  "
              "p99 %.1f  max %.1f"
              % (latencies[0], percentile(latencies, 50),
                 percentile(latencies, 95), percentile(latencies, 99),
                 latencies[-1]))


if __name__ == "__main__":
    main()
