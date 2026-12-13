# macOS 发布与上游合并

`origin` 是 `mqh9007/moonlight-qt`，上游是 `qiin2333/moonlight-qt`。保留上游提交和标签，用普通合并把更新带入 `master`。

```sh
git remote add upstream https://github.com/qiin2333/moonlight-qt.git  # 首次配置
git fetch upstream --tags
git switch master
git merge upstream/master
git push origin master
```

选择已合并的上游正式版，比如 `v6.5.12`。在包含本分支改动的提交上创建 `v6.5.12-mqh-1` 标签并推送。每个上游版本从分支小版本 1 开始，后续修订递增小版本，例如 `v6.5.12-mqh-2`。

```sh
git merge-base --is-ancestor v6.5.12 HEAD
git tag -a v6.5.12-mqh-1 -m "Moonlight V+ 6.5.12-mqh-1"
git push origin v6.5.12-mqh-1
```

GitHub Actions 会构建 Apple Silicon 和 Intel 通用 DMG，并将安装包、SHA-256 校验值和签名更新清单一起发布到本仓库的 Releases。清单私钥保存在 Actions 的 `UPDATE_SIGNING_KEY_PEM`，对应的公开证书是 `app/backend/mqh-update-signing.pem`。macOS 的包版本字段沿用上游数字格式，应用显示版本和安装包文件名带 `-mqh-<小版本号>`。
