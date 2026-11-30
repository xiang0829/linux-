#!/usr/bin/env bash
# interleave.sh —— 按行交替输出两个文本文件（行数未知、可不等长）
# 用法: ./interleave.sh 文本1.txt 文本2.txt
# 思路: awk 用两个 getline 文件流各自顺序取行，单进程、单遍扫描、无临时文件。
awk 'BEGIN {
    while ((getline a < ARGV[1]) > 0) {          # 从文本1 取一行
        print a
        if ((getline b < ARGV[2]) > 0) print b   # 再从文本2 取一行
    }
    while ((getline b < ARGV[2]) > 0) print b    # 文本1 读完，续接文本2 余下各行
    exit                                         # 结束前不再进入主输入循环
}' "$1" "$2"
