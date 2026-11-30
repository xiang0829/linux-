#!/usr/bin/env bash
# 生成实验用测试数据（在 WSL 的 Ubuntu 中运行）：./tools/mkdata.sh
set -e
cd "$(dirname "$0")/.."

# ---- 1. 题面原始文件（LF 换行，供 shell 脚本使用）----
cat > data/文本1.txt <<'EOF'
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
ccccccccccccccccccccccccccccccccccccccc
eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee
ggggggggggggggggggggggggggggggggggggggg
wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww
zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz
EOF

cat > data/文本2.txt <<'EOF'
hhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhh
iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii
jjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjj
nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn
EOF

# ---- 2. 期望输出（用于 diff 逐字节核对）----
cat > data/expected.txt <<'EOF'
aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
hhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhh
ccccccccccccccccccccccccccccccccccccccc
iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii
eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee
jjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjj
ggggggggggggggggggggggggggggggggggggggg
nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn
wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww
zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz
EOF

# ---- 3. Windows 记事本风格（CRLF 换行，供批处理使用）----
crlf() { awk '{ printf "%s\r\n", $0 }' "$1" > "$2"; }
mkdir -p data/win
crlf data/文本1.txt data/win/文本1.txt
crlf data/文本2.txt data/win/文本2.txt
cp data/empty1.txt data/empty2.txt data/win/

# ---- 4. 长度不等的短文件（文本1 只有 3 行）----
head -n 3 data/文本1.txt > data/short1.txt
crlf data/short1.txt data/shortwin1.txt

# ---- 5. 空文件 ----
: > data/empty1.txt
: > data/empty2.txt

# ---- 6. 巨大文件：各 50 万行，约 23 MB ----
awk 'BEGIN { for (i = 1; i <= 500000; i++) printf "L1-%08d %s\n", i, "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA" }' > data/big1.txt
awk 'BEGIN { for (i = 1; i <= 500000; i++) printf "L2-%08d %s\n", i, "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB" }' > data/big2.txt
crlf data/big1.txt data/win/big1.txt
crlf data/big2.txt data/win/big2.txt

wc -l data/文本1.txt data/文本2.txt data/short1.txt data/big1.txt
