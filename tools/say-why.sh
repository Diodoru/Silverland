#!/usr/bin/env bash
# For the CI: puts what failed on the page of the run, where it can be read without the whole log.
# GitHub shows ten of these lines for a step.

# Each data race once, in one piece: both threads, and the first functions of each. What is too long
# is cut in the middle, because the file and the line come last.
awk '/WARNING: ThreadSanitizer/ { report = ""; inside = 1 }
     inside && !/^ *$/ && !/^ +#([6-9]|[0-9][0-9])/ && length(report) < 3500 {
         sub(/ \(silverland_plugin_tests\+.*/, "")
         if (length($0) > 200) $0 = substr($0, 1, 90) " ... " substr($0, length($0) - 99)
         gsub(/%/, "%25")
         report = report $0 "%0A"
     }
     /SUMMARY: ThreadSanitizer/ {
         if (inside && !seen[$0]++ && ++count <= 4) print "::error::" report
         inside = 0
     }' ./*.log

grep -hE '(error|ERROR|SUMMARY|FATAL): |CMake Error|FAILED:|\*\*\*(Failed|Timeout|Exception)|multiple definition|undefined reference' ./*.log |
    grep -v 'SUMMARY: ThreadSanitizer: data race' | # said above
    sort -u | head -30 | cut -c1-400 | sed -e 's/%/%25/g' -e 's/^/::error::/'
