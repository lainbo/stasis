# 发布流程

本文档记录 Stasis 维护者发版与双平台打包的操作步骤。发布到 GitHub Releases 后，用户端会在一天内检测到新版本，并按默认设置自动下载与安装。

## 签名证书前提（macOS）

每次发布 macOS 版本必须使用**同一张签名证书**。更换证书会导致已安装的 Stasis 拒绝自动更新，用户只能手动重新下载安装包并重新授予录屏权限。证书与私钥仅保存在创建它的 Mac 登录钥匙串中，请妥善备份。

## 更新清单的签名密钥

客户端只接受用作者的私钥签过名的更新清单，清单里有安装包的校验值。私钥默认放在发布用的 Mac 的 `~/.config/stasis/update-key.pem`，放在别处时用环境变量 `STASIS_UPDATE_KEY` 指定。对应的公钥是 [resources/update-key.pub](resources/update-key.pub)，编译进程序里。

- **备份私钥**：把它另外存一份在安全的地方，不要提交到仓库或上传到 GitHub。丢了以后，已经安装的 Stasis 收不到自动更新，只能让用户手动下载换了新公钥的版本。
- **1.20.0 及更早的版本**：不检查签名，仍然能照常更新。
- **OpenSSL**：签名用的 ML-DSA-65 需要命令行的 `openssl` 是 3.5 以上，macOS 自带的不支持，用 `brew install openssl` 安装。

## 发布新版本

以发布 `0.2.0` 为例：

1. **升级版本号**：将 [CMakeLists.txt](CMakeLists.txt) 中的 `project(Stasis VERSION …)` 以及 [README.md](README.md)、[README.zh-Hans.md](README.zh-Hans.md) 顶部徽章中的版本号同步改为 `0.2.0`。
2. **构建检查并打包**：
   - **macOS**：运行 `cmake --workflow --preset debug`，全部通过后执行 [scripts/package.sh](scripts/package.sh)（脚本本身不运行测试）生成 `build/Stasis-0.2.0.dmg`：

     ```bash
     cmake --workflow --preset debug && ./scripts/package.sh
     ```

   - **Windows**：在本地 Windows 上跑完检查并执行 [scripts/package.ps1](scripts/package.ps1)（在 VS 2022 的 `x64 Native Tools Command Prompt` 中设置 `CMAKE_PREFIX_PATH` 后运行），再把生成的 `Stasis-0.2.0-Setup.exe` 复制到 Mac 的 `build/` 目录。若手边没有 Windows 机器，先完成第 3 步，再[在 GitHub Actions 上生成 Windows 安装包](#在-github-actions-上生成-windows-安装包)。
3. **提交并推送**：提交版本号修改并推送到 `main`。下一步会自动在 `main` 最新提交上创建 `v0.2.0` 标签。
4. **创建 Release**：把更新说明写进 `build/notes.md`，生成更新清单 `build/latest.json` 和它的签名 `build/latest.json.sig`，和两个安装包一起上传：

```bash
python3 scripts/release_manifest.py 0.2.0 build/notes.md && gh release create v0.2.0 build/Stasis-0.2.0.dmg build/Stasis-0.2.0-Setup.exe build/latest.json build/latest.json.sig --title "Stasis 0.2.0" --notes-file build/notes.md
```

### 发布注意事项

- **更新说明**：会原样渲染在用户的设置窗口里。读者均已安装 Stasis，因此只写版本变更，不写安装方式；支持 Markdown。
- **标签与文件名**：标签必须为 `v<版本号>` 并与 `CMakeLists.txt` 一致；不要重命名脚本生成的安装包文件名。
- **版本递增**：新版本号必须严格高于上一版本，否则客户端不会触发更新。
- **更新清单**：客户端从最新正式版的 `latest.json` 读取版本号、更新说明和安装包的下载地址，不调用 `api.github.com`，它限制同一个网络每小时的匿名请求次数。没有上传清单，或者没有上传同一次生成的 `latest.json.sig` 时，所有用户都收不到更新。
- **双平台同发**：macOS 与 Windows 安装包需放在同一个 Release 中；若漏传某一端，该平台用户不会收到更新。
- **补传安装包或修改更新说明**：两个安装包都放在 `build/` 里，重新生成清单和签名，再覆盖上传改过的文件，清单和签名每次都要一起上传。修改说明时，再用 `gh release edit v0.2.0 --notes-file build/notes.md` 更新 Release 页面：

  ```bash
  python3 scripts/release_manifest.py 0.2.0 build/notes.md && gh release upload v0.2.0 build/latest.json build/latest.json.sig --clobber
  ```

- **灰度/测试**：Draft 与 Pre-release 不会推送给用户，可用于提前验证安装包。

## 在 GitHub Actions 上生成 Windows 安装包

工作流 [.github/workflows/windows.yml](.github/workflows/windows.yml) 会在 GitHub 的 Windows Runner 上从头构建、执行全部检查并打包。它拉取 `main` 分支代码，触发前需先推送：

```bash
gh workflow run windows.yml
```

命令会打印本次运行的 URL，末尾数字即 `<run-id>`。等待完成并下载产物至 `build/`：

```bash
gh run watch <run-id>
gh run download <run-id> -n windows-setup -D build
```

> **注意**：测试与打包并行执行。若任一检查失败导致整个运行标红，即使生成了安装包也**切勿发布**。产物在 GitHub 上保留 7 天。
