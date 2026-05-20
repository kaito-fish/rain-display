"""
ビルド前に map.yahooapis.jp のルートCA証明書を取得し include/root_ca.h を生成する。
証明書が更新されても自動追従するため手動更新は不要。
"""
Import("env")
import subprocess, re, os, hashlib

HOST = "map.yahooapis.jp"
OUT  = os.path.join(env.subst("$PROJECT_DIR"), "include", "root_ca.h")

# openssl s_client で証明書チェーン全体を取得
result = subprocess.run(
    ["openssl", "s_client", "-connect", f"{HOST}:443", "-showcerts"],
    input=b"", capture_output=True, timeout=15
)

pem_blocks = re.findall(
    b"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----",
    result.stdout, re.DOTALL
)

if not pem_blocks:
    print(f"ERROR: fetch_cert.py: {HOST} から証明書を取得できませんでした")
    import sys; sys.exit(1)

# チェーンの末尾がルートCA（自己署名）
root_pem = pem_blocks[-1].decode()

digest = hashlib.md5(root_pem.encode()).hexdigest()
if os.path.isfile(OUT):
    with open(OUT) as f:
        if digest in f.read():
            print(f"fetch_cert.py: 証明書に変化なし、スキップ ({HOST})")
            Return()

escaped = "\n".join(f'  "{line}\\n"' for line in root_pem.splitlines())
header = f"""\
// 自動生成ファイル — fetch_cert.py により {HOST} から取得
// 手動編集しないこと (md5:{digest})
#pragma once
static const char ROOT_CA[] =
{escaped};
"""

with open(OUT, "w") as f:
    f.write(header)
print(f"fetch_cert.py: 証明書を更新しました ({HOST})")
