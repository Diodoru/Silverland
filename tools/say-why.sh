#!/usr/bin/env bash
# For the CI: puts what failed on the page of the run, where it can be read without the whole log.
grep -hE '(error|ERROR|SUMMARY|WARNING): |FAILED:|\*\*\*(Failed|Timeout|Exception)|multiple definition|undefined reference' ./*.log |
    sort -u | head -30 | cut -c1-400 | sed -e 's/%/%25/g' -e 's/^/::error::/'
