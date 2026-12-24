# plan33.1 Linux版の比較基準

2026年12月24日に、実装変更前の端末とランチャーを確認した。計測対象は`feature/plan33`の`dcf4f32f`にあるLinux版のビルド済みアプリケーションである。端末の実行ファイルのSHA-256は`755f7651346fc23fa921c8c5b30f652f344259fd2616f197d1829c4c9785374e`だった。以降の段階では同じ入力条件で計測し、この値と操作結果を比較する。

## 入力から画面反映までの時間

[既存の計測プログラム](../../../elder-terms-terminal/tests/performance/run-latency.mts)を使い、Xvfb上の端末に12回キーを送った。各キーについて、相手のプログラムが入力を受け取る時刻と、応答を画面の画素から観測できる時刻を記録した。[集計プログラム](../../../elder-terms-terminal/tests/performance/analyze-latency.mts)が全12件の順序と欠落を検査した。SSHでは試験用サーバーと一時鍵を使い、普段の接続設定や外部のサーバーには触れていない。

| 条件 | Local | SSH |
| --- | ---: | ---: |
| キー数 | 12 | 12 |
| 送出から画面上の応答までの中央値 | 16.478ms | 32.610ms |
| 同じ時間の95パーセンタイル | 17.778ms | 64.442ms |
| 送出から相手プログラムへの到達までの中央値 | 1.150ms | 1.417ms |
| 同じ時間の95パーセンタイル | 2.537ms | 41.617ms |

どちらも80列×24行、フォント12、Cairo描画、履歴0行、出力負荷なし、リンク表示ありの条件である。区間計測と動画撮影は無効にした。計測したのは画素であり、物理モニターでの表示完了時刻ではない。12件の95パーセンタイルは最大値と等しくなるため、分布の比較には追加の反復が必要である。LocalとSSHの数値も1回ずつの参考値として扱う。

再計測するときは次のコマンドを使う。出力先のディレクトリーは事前に存在しない名前にする。記録された`configuration.json`には設定と実行ファイルのハッシュが入り、`summary.json`に各キーと集計値が入る。

```bash
xvfb-run -a node elder-terms-terminal/tests/performance/run-latency.mts artifacts/plan33/baseline-local 0 plain idle 12 0 cairo off 0 on none local
node elder-terms-terminal/tests/performance/analyze-latency.mts artifacts/plan33/baseline-local
xvfb-run -a node elder-terms-terminal/tests/performance/run-latency.mts artifacts/plan33/baseline-ssh 0 plain idle 12 0 cairo off 0 on none ssh
node elder-terms-terminal/tests/performance/analyze-latency.mts artifacts/plan33/baseline-ssh
```

## シェル内の問い合わせとタブ移動

[既存のドッキング性能試験](../../../elder-terms-terminal/tests/terminal-docking-performance.mts)をLocal端末で実行した。同じシェルのプロセスIDが移動前、移動先、戻った後の3段階で一致した。端末からカーソル位置を問い合わせて応答を受け取る時間を、各段階で28回測った。最初の4回を除いた中央値は、移動前0.20ms、移動先0.13ms、戻った後0.41msだった。

64KiBの出力と問い合わせを合わせた中央値は、順に3.84ms、4.68ms、4.16msだった。こちらは各段階で12回測り、最初の1回を除いている。この試験は端末内の往復時間を測るもので、前節のキー送出から画面反映までの時間とは測定区間が違う。

[SSHとSFTPのドッキング試験](../../../elder-terms-terminal/tests/terminal-docking-ssh.sh)も成功した。試験は同じSSHシェルの継続を確認し、タブを移す前後にSFTPで同じファイルを受け取って内容を比較する。[Waylandのドッキング試験](../../../elder-terms-terminal/tests/terminal-docking-wayland.mjs)はWeston上で成功した。両試験とも終了時に一時D-BusやX11の接続終了メッセージが出たが、終了コードは0だった。

## ランチャーとデスクトップ連携

X11では[ホットキー](../../../elder-terms/tests/hotkey-lifecycle.test.ts)と[トレイ](../../../elder-terms/tests/tray-lifecycle.test.ts)の試験を実行した。初回は測定中に実行ファイルが切り替わり、wxGTKの共有ライブラリが見つからずに11件が終了コード127で失敗した。変更前の基準には含めていない。

wxGTK版では保存後もショートカット入力欄にフォーカスが残り、Ctrl+Wを接続先のホットキーとして取り込む問題があった。保存できたら一覧にフォーカスを戻すように変更した。共有ライブラリを配置して再実行したところ、ランチャーの全11ファイルで126件が成功し、1件をスキップした。

WaylandではWeston上で画面配置と端末の移動を試した。GNOME、KDE Plasma、Swayでのホットキー登録やトレイ表示は未確認である。

## 33.2 wx端末の受信中の入力遅延

2026年12月24日に、接続設定を指定して起動できるようにしたwx端末をXvfbで測った。実行ファイルのSHA-256は`29e1754453afa8312c68fe6b295823fd8466a681d79da5bc5f1f530093bb2b01`。冒頭と同じ計測プログラムで実行ファイルだけを切り替えた。各条件とも12キーを送り、入力と画面上の応答の順序を確認した。

| 条件 | 送出から表示までの中央値 | 同95パーセンタイル | 送出から相手への到達までの中央値 | 同95パーセンタイル |
| --- | ---: | ---: | ---: | ---: |
| 既存GTK端末、出力なし | 16.478ms | 17.778ms | 1.150ms | 2.537ms |
| wx端末、出力なし | 16.249ms | 16.392ms | 0.531ms | 2.028ms |
| wx端末、行を書き換えながら受信 | 16.251ms | 32.508ms | 0.591ms | 3.398ms |
| wx端末、同じ条件でウインドウも録画 | 28.756ms | 38.237ms | 1.507ms | 5.638ms |

`overwrite`では10msごとに3行目を8回書き換えた。録画なしでは1キー目が届いた時点では更新前で、2キー目が届いた時点では88回、最後のキーが届いた時点では1056回更新していた。録画にはFFV1を使った。冒頭、中間、末尾の画像で、入力を示す色と行の書き換えを確認した。録画中の値には画像の取得と保存にかかった時間を含む。

既存GTK端末は設定で80列×24行とフォントサイズ12を指定した。wx端末が読み込むローカル設定はコマンドと端末種別で、画面の大きさとフォントは試作版の初期値を使う。サンプル数も少ないため、表は各条件の参考値として使う。

次の例ではwxGTKを有効にしたビルド先を`.build`とした。出力先はまだ存在しないディレクトリーを指定する。

```bash
make -C elder-terms-terminal/tests/performance all
mkdir -p artifacts/plan33
export ELDER_LATENCY_BINARY="$PWD/.build/elder-terms-terminal/wx-terminal"
measure_wx_terminal() {
  local destination="artifacts/plan33/$1"
  xvfb-run -a node elder-terms-terminal/tests/performance/run-latency.mts \
    "$destination" 0 plain "$2" 12 "$3" cairo off 0 on "$4" local
  node elder-terms-terminal/tests/performance/analyze-latency.mts "$destination"
}
measure_wx_terminal idle idle 0 none
measure_wx_terminal overwrite overwrite 12 none
measure_wx_terminal video overwrite 12 full
```

行を連続して追加する`append`では2キー目、スクロール領域を設ける`transcript`では1キー目で、所定の位置の色を10秒以内に確認できなかった。起動時の行数の変更やスクロールで色の位置が変わる可能性がある。入力の欠落と観測位置のずれは区別できていない。この2条件は集計から除いた。

### 起動時の行列数をそろえた後の再測定

2026年12月25日に上記の2条件を調べ直した。ソフトウェア描画では、端末の初期値が80列×24行のままシェルが起動し、直後に112列×33行に変わっていた。画面の最下行に色を付ける `transcript` では、この変更で測定位置がずれた。端末の表示とシェルに通知する行列数が一致してから起動するようにした。初期表示の直後とキー入力後に `stty size` が同じ結果を返すことを[試験](../../../elder-terms-terminal/tests/wx-terminal-compact.sh)で確かめた。

`append` では、初めてスクロールしたときに先頭行が下に9ピクセル移動していた。これは[boxrigの自動配置](https://github.com/kekyo/boxrig/blob/5cd85743c0e1c09aa2f453f6efeb2d03aab803d9/docs/ja/fonts-and-layout.md#L120)による。測定開始時点で履歴を100行入れ、スクロール開始後の配置で12キーを測った。履歴がない状態からの最初のスクロールは、この測定に含めていない。

| 受信中の表示 | キー送出から表示までの中央値 | 同95パーセンタイル | 相手への到達までの中央値 | 同95パーセンタイル |
| --- | ---: | ---: | ---: | ---: |
| 行を追加する `append` | 22.609ms | 25.129ms | 0.762ms | 1.735ms |
| 領域内をスクロールする `transcript` | 22.441ms | 26.598ms | 0.697ms | 2.752ms |
| 3行目を書き換える `overwrite` | 27.256ms | 30.921ms | 0.993ms | 2.763ms |

今回はタイトルバーと送受信表示を含むウインドウを録画した。3条件とも12キーの応答が順番に表示された。録画の冒頭、中間、末尾を目視で確認した。別の試験を並行実行していたため、数値は当該環境での参考値である。

```bash
export ELDER_LATENCY_BINARY="$PWD/.build/elder-terms-terminal/wx-terminal"
for mode in append transcript overwrite; do
  history_lines=0
  if [ "$mode" = append ]; then history_lines=100; fi
  output="artifacts/plan33/recording-$mode"
  xvfb-run -a node elder-terms-terminal/tests/performance/run-latency.mts \
    "$output" "$history_lines" plain "$mode" 12 12 cairo off 0 on full local
  node elder-terms-terminal/tests/performance/analyze-latency.mts "$output"
done
```

## 33.7 タブの移動前後と移動中の応答

[既存の測定プログラム](../../../elder-terms-terminal/tests/terminal-docking-performance.mts)で同じ問い合わせと64KiBのデータを使い、両方の実装でローカル端末とSSH端末を改めて測った。12月25日に各条件で3回測定し、各回の中央値からさらに中央値を求めた。各回とも、問い合わせは28回中の最初の4回、64KiBの送信は12回中の最初の1回を集計から除いた。

| 端末と測定区間 | 単独表示 | 2つのタブで表示 | 別ウインドウへ移動後 |
| --- | ---: | ---: | ---: |
| 既存GTK版のローカル端末、問い合わせ | 0.20ms | 0.29ms | 0.19ms |
| wx版のローカル端末、問い合わせ | 0.15ms | 0.37ms | 0.15ms |
| 既存GTK版のSSH端末、問い合わせ | 0.47ms | 0.30ms | 0.43ms |
| wx版のSSH端末、問い合わせ | 0.32ms | 0.43ms | 0.24ms |
| 既存GTK版のローカル端末、64KiBと問い合わせ | 3.18ms | 3.22ms | 3.45ms |
| wx版のローカル端末、64KiBと問い合わせ | 3.10ms | 3.22ms | 9.10ms |
| 既存GTK版のSSH端末、64KiBと問い合わせ | 52.11ms | 54.94ms | 51.27ms |
| wx版のSSH端末、64KiBと問い合わせ | 54.21ms | 59.25ms | 54.54ms |

wx版の測定では、2つ目のタブを開き、元のタブに切り替え、そのタブをF6で移した。測定後に元のウインドウへ戻した。3段階とも同じシェルのプロセスIDを確認した。既存版では別々のウインドウを結合してから切り離した。画面の広さや操作が異なるため、数値からプロセス構成だけの効果は判断できない。

### 入力が再開するまでの測り方

[共通のキー送出試験](../../../elder-terms-terminal/tests/terminal-docking-input.sh)では、タブを別ウインドウに移す直前に `x` を送った。移動先の表示を確認してフォーカスを移し、`y` を送った。同じシェルがこの順で2文字を受け取ったことを確認し、受け取った時刻の差を測った。

| 端末 | 1回目 | 2回目 | 3回目 | 中央値 |
| --- | ---: | ---: | ---: | ---: |
| 既存GTK版のローカル端末 | 105.3ms | 122.2ms | 112.8ms | 112.8ms |
| wx版のローカル端末 | 85.7ms | 94.8ms | 100.0ms | 94.8ms |
| 既存GTK版のSSH端末 | 112.3ms | 148.8ms | 139.3ms | 139.3ms |
| wx版のSSH端末 | 67.4ms | 72.2ms | 86.1ms | 72.2ms |

測定区間には移動のショートカット、X11で移動先を見つける時間、フォーカスの移動を含む。今回はどちらの接続でもwx版で次の入力が早く届いた。一方、移動後のローカル端末で64KiBを処理する時間はwx版で5.14〜15.33msとばらついた。ほかの試験も並行していたため、処理速度が安定して向上するとは言えない。

[移動中の試験](../../../elder-terms-terminal/tests/wx-terminal-tabs.sh)では、毎回違う列にカーソルを置き、端末からその位置を読み取った。録画中の180回の応答はすべて順序と内容が一致した。隣り合う応答の間隔は最長57.931msだった。この値には試験側が毎回入れる3msの待ち時間とプロセスの実行待ちも含む。利用者のキー入力が実際に停止した時間は、この値からは分からない。

```bash
export ELDER_WX_TERMINAL="$PWD/.build/elder-terms-terminal/wx-terminal"
node elder-terms-terminal/tests/terminal-docking-performance.mts --local
node elder-terms-terminal/tests/terminal-docking-performance.mts --ssh
ELDER_WX_TAB_VIDEO="$PWD/artifacts/plan33/tabs.mkv" \
  xvfb-run -a elder-terms-terminal/tests/wx-terminal-tabs.sh "$ELDER_WX_TERMINAL"
ELDER_WX_COMPACT_VIDEO="$PWD/artifacts/plan33/header.mkv" \
  xvfb-run -a elder-terms-terminal/tests/wx-terminal-compact.sh "$ELDER_WX_TERMINAL"
```

上の2つの測定にはKWinのX11版を使った。`ELDER_WX_TERMINAL` を指定しない場合は従来どおりGTK3版を測る。録画にはFFmpegを使う。
