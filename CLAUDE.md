# skplugins

オーディオプラグイン(VST3 / AU / Standalone。VST2 は出さない)を複数まとめて管理する monorepo。JUCE + CMake で作り、DSP・UI・ビルド設定はプラグイン間で使い回す。対象 OS は macOS と Windows。

## 必読ドキュメント

- `docs/architecture.md` — フォルダ構成、使い回す要素の置き場所の決め方、UI の方針
- `docs/release.md` — リリースの仕組み(版番号、zip の中身、署名していないこと)
- `docs/plugin-formats.md` — 出力フォーマット(VST2 を出さない理由を含む)、プラグインの ID、リリース後に変えられないもの

## 進め方

- タスク管理は GitHub Issues(`gh issue list`)。着手時に Issue を参照し、自身を Assign(`gh issue edit <番号> --add-assignee @me`)してから進める。着手時(作業を始める前)に `start-task` スキルで master を最新にし、worktree をそこに追従させる。完了時にクローズする
- PR がマージされたら `sync-main` スキルでメインの checkout(master)を最新にする
- PR がマージされたら `cleanup-worktrees` スキルで、マージ済み・使っていない worktree と消えた worktree の残骸を片付ける。別セッションが使っている worktree や未 push のコミットがあるものは残す
- **ユーザーへの応答・報告は日本語で書く。** ツールの出力やシステムの通知が英語続きでも、最終報告まで日本語を保つ
- **憶測で回答しない。**
- **仕様を独断で決めない。実装前に確認する。** Issue・docs に書かれていない挙動(パラメータの範囲・初期値・単位、プリセットや保存済みの状態の扱い、バスの構成、UI の表示の範囲、上限値など)が実装に要るとわかったら、その時点で実装を止め、決めごとを「何を・選択肢・推奨と理由」の形で列挙してユーザーに確認する。「推奨案で進めます」と書いて先に実装するのも独断に含む。確認が取れたものだけ実装する
- 確認は本文に箇条書きで並べず、AskUserQuestion ツールの質問形式で投げる。推奨案は先頭の選択肢に「(推奨)」を付け、理由は選択肢の説明に書く
- **JUCE・プラグイン規格(VST3 / AU)・DAW の性質は、公式のドキュメントか、固定している版のソース(`.deps/juce-<版>`)で確かめてから提案する。** 手元で 1 回動いた結果で一般化しない。仕様に無いことは「仕様に無い」と書く
- **リリース後に変えると互換性が壊れるもの(`PLUGIN_CODE`・メーカーコード・パラメータの ID・`JUCE_VST3_CAN_REPLACE_VST2`)は、理由があっても独断で変えない。** `docs/plugin-formats.md` を読んでからユーザーに確認する
- UI に変化がある変更は、Standalone 版をビルドして起動し、実際の描画を確認して、該当部分のスクリーンショットを PR にコメントで添付する(コメントの 1 行目は `## Screenshot` にする。`review-pr` はこの見出しの無いコメントを人の指摘として読む。`gh` CLI は画像添付不可。ブラウザで PR のコメント欄にアップロードする)。この投稿は毎回の確認なしで行ってよい
- **コミットメッセージの件名には、そのコミットで何を変えたか(挙動・対象)を書く。**作業の手順・回数・汎用語だけの件名は禁止する。件名だけで `git log` / `git blame` から変更の中身がわかるようにする。本文にはその変更の「なぜ」を書く。件名の形式(Issue 番号の付け方・長さ)は決めない。既存の履歴は書き換えない
  - 悪い例: `2 回目のレビューの指摘を直す` / `指摘を直す` / `修正` / `対応` / `レビュー対応` / `WIP` / `CI を直す`
  - 良い例: `ゲインが -60 dB 以下のとき、出力を無音にする` / `テスト名を、サンプルレートを問わない条件に合わせる`
  - レビューの指摘への対応も同じ。指摘とコミットの対応は `review-pr` の記録コメントに SHA で残すので、メッセージには書かなくてよい
- PR を出したら `review-pr` スキルでレビューする。`/code-review`(high)で PR を見て、指摘には直して push まで自動で対応し、結果を PR コメントにまとめる。仕様の判断が要る指摘だけはユーザーに聞く。レビューを待つあいだに CI も並行して待つ。対応のたびにコミットして push し、新しい head でまた見る。レビューは 2 回までで、2 回目の指摘に対応したら、もうレビューせずにマージへ進む。CI を待つ前に base との衝突を確かめ、衝突していれば base を取り込んで解消する(解消のあとのレビューは 2 回に数えない。2 回目のあとにするのは 1 回まで)。Dependabot の PR にも同じく使う。**マージの条件(`review-pr` スキルの「6. マージする」が正)がそろうまではマージしない。**条件がそろったら、マージコミットでマージして `sync-main` → `cleanup-worktrees` を流す(このマージは毎回の確認なしで行ってよい)
- 複数のプラグインで使うものは `libs/` に置き、プラグインの中に複製しない(置き場所の決め方は `docs/architecture.md`)
- オーディオスレッド(`processBlock` とそこから呼ぶもの)では、メモリの確保・ロック・ファイルやネットワークの入出力・ログ出力をしない

## スタック

JUCE 9(AGPLv3 で利用)/ CMake 3.25+ / C++20 / Catch2(単体テスト)/ clang-format(`.clang-format`)

- 検証コマンド: `bash scripts/check.sh`(configure → 全プラグインのビルド → 単体テスト。CI の `check` ジョブと同じ内容。Release でビルドし、OS のプラグインフォルダには触れない)
- 開発用のビルド: `cmake --preset dev && cmake --build --preset dev`(Debug。ビルド後に OS のプラグインフォルダへコピーするので、DAW から読める)
- 依存(JUCE・Catch2)の版は `cmake/Dependencies.cmake` で固定する。取ってきたソースはメインの checkout の `.deps/<名前>-<版>`(gitignore 済)に置き、全 worktree で共有する。依存のビルドは共有せず、ビルドフォルダごとに分かれる
- 新しいプラグインは `bash scripts/new-plugin.sh <フォルダ名> <クラス名の接頭辞> <PLUGIN_CODE> "<表示名>"` で `plugins/_template` から作る。`plugins/` 直下のフォルダは自動でビルド対象になる
- 会社名・メーカーコード・Bundle ID・出力フォーマット・版番号は `cmake/SkPlugin.cmake` が全プラグイン共通で決める。プラグインの `CMakeLists.txt` では上書きできない
- 版番号は全プラグイン共通。`version.txt` に major.minor を書き、patch はリリースのワークフローの実行番号が入る。手元のビルドでは patch は 0
- **master にマージすると、`.github/workflows/release.yml` が全プラグイン(`plugins/_template` を除く)を macOS / Windows 向けにビルドし、GitHub Releases で公開する。** master に入れたものはそのまま配布される。配布の形は `docs/release.md`
- 手元の macOS は Xcode ではなく Command Line Tools だけなので、Xcode ジェネレーター(`-G Xcode`)と AUv3 は使えない
