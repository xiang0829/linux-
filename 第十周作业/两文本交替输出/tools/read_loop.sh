#!/usr/bin/env bash
# 对照：纯 bash 内建 read，两个文件描述符交替读
exec 3<"$1" 4<"$2"
while IFS= read -r a <&3; do
    printf '%s\n' "$a"
    IFS= read -r b <&4 && printf '%s\n' "$b"
done
while IFS= read -r b <&4; do printf '%s\n' "$b"; done
