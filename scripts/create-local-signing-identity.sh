#!/usr/bin/env bash
# 在登录钥匙串里创建一个自签名的代码签名证书，只用于本机开发构建。
# 用固定的证书签名后，重新构建不会让“录屏与系统录音”权限失效。
set -euo pipefail

NAME="${1:-Stasis Local Development}"

if security find-certificate -c "$NAME" >/dev/null 2>&1; then
    echo "钥匙串里已经有名为“$NAME”的证书，不再重复创建。"
    exit 0
fi

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT
P12_PASSWORD="$(openssl rand -hex 16)"

cat >"$WORK_DIR/cert.cnf" <<EOF
[req]
distinguished_name = dn
x509_extensions = ext
prompt = no
[dn]
CN = $NAME
[ext]
basicConstraints = critical, CA:false
keyUsage = critical, digitalSignature
extendedKeyUsage = critical, codeSigning
EOF

openssl req -x509 -newkey rsa:2048 -sha256 -days 3650 -nodes \
    -config "$WORK_DIR/cert.cnf" -keyout "$WORK_DIR/key.pem" -out "$WORK_DIR/cert.pem" 2>/dev/null

# macOS 的 security 命令只能读取旧式加密的 p12 文件。
LEGACY=()
openssl pkcs12 -help 2>&1 | grep -q -- "-legacy" && LEGACY=(-legacy)
openssl pkcs12 -export "${LEGACY[@]}" -name "$NAME" \
    -inkey "$WORK_DIR/key.pem" -in "$WORK_DIR/cert.pem" \
    -out "$WORK_DIR/identity.p12" -passout "pass:$P12_PASSWORD"

security import "$WORK_DIR/identity.p12" -k "$HOME/Library/Keychains/login.keychain-db" \
    -P "$P12_PASSWORD" -T /usr/bin/codesign

echo "已创建签名证书“$NAME”。配置构建时加上："
echo "  cmake --preset debug -DSTASIS_CODESIGN_IDENTITY=\"$NAME\""
