<p align="center">
    <a href="https://systeminformer.com">
        <img src="https://github.com/winsiderss/systeminformer/raw/master/SystemInformer/resources/systeminformer-128x128.png"/>
    </a>
    <h1 align="center">System Informer</h1>
    <h5 align="center">A free, powerful, multi-purpose tool that helps you monitor system resources, debug software and detect malware.</h5>
    <h6 align="center">Brought to you by Winsider Seminars & Solutions, Inc.</h6>
</p>
<p align="center">
    <a href="https://github.com/winsiderss/systeminformer/actions/workflows/msbuild.yml"><img src="https://img.shields.io/github/actions/workflow/status/winsiderss/systeminformer/msbuild.yml?branch=master&style=for-the-badge"/></a>
    <a href="https://github.com/winsiderss/systeminformer/graphs/contributors"><img src="https://img.shields.io/github/contributors/winsiderss/systeminformer.svg?style=for-the-badge&color=blue"/></a>
    <a href="https://opensource.org/licenses/MIT"><img src="https://img.shields.io/badge/license-MIT-blue.svg?style=for-the-badge&color=blue"/></a>
</p>
<p align="center">
    <a href="https://systeminformer.com/downloads"><img src="https://img.shields.io/github/downloads/winsiderss/si-builds/total.svg?style=for-the-badge&color=blue"/></a>
    <a href="https://somsubhra.github.io/github-release-stats/?username=winsiderss&repository=systeminformer"><img src="https://img.shields.io/github/downloads/winsiderss/systeminformer/total.svg?style=for-the-badge&color=blue&label="/></a>
    <a href="https://sourceforge.net/projects/processhacker/files/stats/timeline?period=monthly"><img src="https://img.shields.io/sourceforge/dt/processhacker.svg?style=for-the-badge&color=blue&label="/></a>
</p>
<p align="center">
    <a href="https://discord.com/invite/k2MQd2DzC2"><img src="https://img.shields.io/badge/Discord-grey?style=for-the-badge&logoColor=white&logo=discord"/></a>
    <a href="https://x.com/systeminformer"><img src="https://img.shields.io/badge/Twitter-grey?style=for-the-badge&logoColor=white&logo=x"/></a>
    <a href="https://systeminformer.com"><img src="https://img.shields.io/badge/Website-grey?style=for-the-badge&logo=data:image/svg%2bxml;base64,PHN2ZyB2aWV3Qm94PSIwIDAgMTIgMTIiIGZpbGw9Im5vbmUiIHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8yMDAwL3N2ZyI+PGNpcmNsZSBjeD0iNiIgY3k9IjYiIHI9IjUuNSIgc3Ryb2tlPSJ3aGl0ZSIvPjxlbGxpcHNlIGN4PSI2IiBjeT0iNiIgcng9IjUuNSIgcnk9IjIiIHRyYW5zZm9ybT0icm90YXRlKDkwIDYgNikiIHN0cm9rZT0id2hpdGUiLz48cGF0aCBkPSJNMSA2SDExIiBzdHJva2U9IndoaXRlIiBzdHJva2UtbGluZWNhcD0icm91bmQiLz48L3N2Zz4="/></a>
</p>

## System requirements

Windows 10 or higher, 32-bit or 64-bit.

## Features

* A detailed overview of system activity with highlighting.
* Graphs and statistics allow you quickly to track down resource hogs and
  runaway processes.
* Can't edit or delete a file? Discover which processes are using that file.
* See what programs have active network connections, and close them if
  necessary.
* Get real-time information on disk access.
* View detailed stack traces with kernel-mode, WOW64 and .NET support.
* Go beyond services.msc: create, edit and control services.
* Small, portable and no installation required.
* 100% [Free Software](https://www.gnu.org/philosophy/free-sw.en.html)
  ([MIT](https://opensource.org/licenses/MIT))

## Building the project

Requires Visual Studio (2022 or later).

After cloning the repo run `build_init.cmd` located in the `build` directory,
this doesn't not run again unless there are updates to the tools or third party
libraries.

Execute `build_release.cmd` located in the `build` directory to compile the
project or load the `SystemInformer.sln` and `Plugins.sln` solutions if you
prefer building the project using Visual Studio.

You can download the free
[Visual Studio Community Edition](https://www.visualstudio.com/vs/community/)
to build the System Informer source code.

See the [build readme](./build/README.md) for more information or if you're
having trouble building.

## Enhancements/Bugs

Please use the
[GitHub issue tracker](https://github.com/winsiderss/systeminformer/issues) for
reporting problems or suggesting new features.

## Settings

Application grouping keeps children under their parents only when they run the
same executable. Applications launched by Explorer, such as Code and Zoom, appear
as separate top-level rows. Same-executable groups are initially collapsed;
expanding a group keeps it expanded as new children arrive. Group rows show their
combined usage whether expanded or collapsed, and CPU/memory sorting uses those
same totals so expanding a group does not move it to a different position.

To restore the previous sorting behavior, clear **Group processes by application**
under **View > Processes**, or in the **Advanced** options checklist.
The existing **Sort child processes** option can also preserve the tree, so leave
it off if you want a fully flat sorted list. The advanced setting is
`GroupProcesses` (default: `1`).

Right-click a process-list column heading and choose **Edit columns…** to show,
hide, or reorder columns. **RAM usage (working set)** counts pages currently
resident in RAM, including private and shared pages. Shared pages can be counted
in multiple processes, so process and group totals overlap and do not represent
unique system RAM use. **Private commit (Private Bytes)** measures privately
committed memory, including memory that is not currently in RAM. **Private RAM
(private WS)** counts RAM-resident memory that is not shared. Group rows show
their combined value for each metric.
New layouts show RAM alongside private commit. After upgrading, the first launch
adds both columns side by side to existing layouts once, preserving the order and
widths of the other saved columns. You can hide either column afterward.
If RAM is hidden, enable it through **Edit columns…**. Hover over a memory value
for a short explanation of the metric.

同じ実行ファイルの子プロセスだけをまとめ、初期状態で折りたたみます。
Explorer が起動した Code や Zoom など、別のアプリはそれぞれ独立した行に表示します。
グループの親行には、展開・折りたたみに関係なくグループ内の合計使用量を表示します。
展開操作で並べ替えの値が変わり、別の位置へ飛ぶことはありません。
個別表示に戻すには、**View > Processes** または **Advanced** の設定一覧で
**同じアプリのプロセスをまとめる**をオフにしてください。既存の
**Sort child processes** もオフにすると、並べ替え時に完全な個別表示になります。

プロセス一覧の列見出しを右クリックして **列の編集…** を選ぶと、列の表示・非表示や順序を変更できます。
**RAM使用量（ワーキングセット）** は、現在RAMに常駐しているプライベートページと共有ページの量です。
共有ページは複数のプロセスに重複して計上されるため、プロセスやグループの合計はシステムRAMの固有使用量とは一致しません。
**コミット量（Private Bytes）** はプライベートなコミット量で、現在RAMに常駐していない領域も含みます。
**専用RAM使用量（プライベートWS）** は共有ページを除くRAM常駐量です。グループ行には各指標の合計を表示します。
新しいレイアウトではRAM使用量をコミット量の隣に表示します。アップグレード後の初回起動時にも、
既存レイアウトへこの2列を一度だけ隣り合わせに追加し、他の列の順序と幅は保持します。
追加後はどちらの列も非表示にできます。RAM列が表示されていない場合は **列の編集…** で追加してください。
メモリの数値にマウスを重ねると、指標の説明を確認できます。

If you are running System Informer from a USB drive, you may want to
save System Informer's settings there as well. To do this, create a
blank file named "SystemInformer.exe.settings.xml" in the same
directory as SystemInformer.exe. You can do this using Windows Explorer:

1. Make sure "Hide extensions for known file types" is unticked in
   Tools > Folder options > View.
2. Right-click in the folder and choose New > Text Document.
3. Rename the file to SystemInformer.exe.settings.xml (delete the ".txt"
   extension).
