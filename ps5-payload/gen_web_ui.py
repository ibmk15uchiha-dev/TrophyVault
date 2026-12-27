import pathlib

HTML = r'''<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>TrophyVault — PS5 Trophy Studio</title>
<link rel="icon" type="image/png" href="/logo.png">
<style>
:root{
  --bg:#070b14;--bg2:#0e1525;--panel:#11192c;--panel2:#18233c;
  --line:#24324d;--line-hi:#38bdf8;--text:#f8fafc;--muted:#94a3b8;
  --accent:#38bdf8;--accent-hi:#7dd3fc;--indigo:#6366f1;
  --ok:#10b981;--warn:#f59e0b;--danger:#f43f5e;
  --plat:#e0f2fe;--gold:#fbbf24;--silver:#cbd5e1;--bronze:#e09f6d;
}
*{box-sizing:border-box;margin:0;padding:0}
html,body{height:100%;background:radial-gradient(900px 480px at 8% -12%,rgba(56,189,248,.16) 0%,transparent 60%),radial-gradient(800px 460px at 95% -5%,rgba(99,102,241,.15) 0%,transparent 58%),var(--bg);color:var(--text);font-family:'Segoe UI',system-ui,-apple-system,Roboto,sans-serif;font-size:14px;-webkit-font-smoothing:antialiased}
.app{display:flex;flex-direction:column;height:100vh;min-height:600px}
header{display:flex;align-items:center;gap:11px;flex-wrap:wrap;padding:11px 18px;background:rgba(11,16,28,.92);border-bottom:1px solid var(--line);backdrop-filter:blur(10px)}
.brand{display:flex;align-items:center;gap:11px;font-weight:800;font-size:18px;letter-spacing:-.2px;margin-right:auto}
.brand .brand-logo{width:38px;height:38px;border-radius:11px;border:1px solid rgba(56,189,248,.45);box-shadow:0 4px 16px rgba(56,189,248,.22);object-fit:cover}
.brand-sub{font-size:11px;color:var(--accent);font-weight:700;letter-spacing:.9px;text-transform:uppercase;display:block;margin-top:1px}
.meta{font-size:12px;color:var(--muted);font-weight:500}
.user-box{display:flex;align-items:center;gap:8px;background:var(--panel);border:1px solid var(--line);border-radius:11px;padding:5px 10px}
.user-box label{font-size:12px;color:var(--muted);font-weight:600}
select,input[type=search],input[type=file]{background:#0b111f;color:var(--text);border:1px solid var(--line);border-radius:9px;padding:6px 10px;font-size:13px;outline:none;transition:border-color .15s}
select{font-weight:600}
#userSel{min-width:190px;max-width:280px}
select:focus,input:focus,button:focus{outline:2px solid var(--accent);outline-offset:1px}
.gp-focus{outline:3px solid #facc15 !important;outline-offset:2px;box-shadow:0 0 0 5px rgba(250,204,21,.2)!important;position:relative;z-index:2}
.badge{display:inline-flex;align-items:center;gap:3px;font-size:10.5px;font-weight:700;padding:2px 8px;border-radius:999px;letter-spacing:.25px;white-space:nowrap}
.b-ok{background:rgba(16,185,129,.15);color:#34d399;border:1px solid rgba(16,185,129,.32)}
.b-warn{background:rgba(245,158,11,.15);color:#fbbf24;border:1px solid rgba(245,158,11,.35)}
.b-danger{background:rgba(244,63,94,.16);color:#fb7185;border:1px solid rgba(244,63,94,.38)}
.b-info{background:rgba(56,189,248,.14);color:#7dd3fc;border:1px solid rgba(56,189,248,.32)}
.b-muted{background:rgba(148,163,184,.12);color:#cbd5e1;border:1px solid rgba(148,163,184,.24)}
.b-plat{background:rgba(224,242,254,.14);color:var(--plat);border:1px solid rgba(224,242,254,.35)}
.b-gold{background:rgba(251,191,36,.15);color:var(--gold);border:1px solid rgba(251,191,36,.35)}
.b-silver{background:rgba(203,213,225,.12);color:var(--silver);border:1px solid rgba(203,213,225,.3)}
.b-bronze{background:rgba(224,159,109,.15);color:var(--bronze);border:1px solid rgba(224,159,109,.34)}
button{cursor:pointer;background:var(--panel2);color:var(--text);border:1px solid var(--line);border-radius:9px;padding:7px 12px;font-size:12.5px;font-weight:650;transition:all .15s;white-space:nowrap}
button:hover:not(:disabled){background:#21304f;border-color:var(--line-hi)}
button:active:not(:disabled){transform:translateY(1px)}
button:disabled{opacity:.38;cursor:not-allowed}
button.primary{background:linear-gradient(135deg,#0284c7,#4f46e5);border-color:rgba(125,211,252,.55);box-shadow:0 2px 10px rgba(56,189,248,.2)}
button.primary:hover:not(:disabled){background:linear-gradient(135deg,#0ea5e9,#6366f1);border-color:#bae6fd}
button.ok{background:linear-gradient(135deg,#059669,#0d9488);border-color:rgba(52,211,153,.5)}
button.danger{background:rgba(136,19,55,.55);border-color:rgba(244,63,94,.5);color:#ffe4e6}
button.danger:hover:not(:disabled){background:rgba(159,18,57,.72)}
button.sm{padding:4px 9px;font-size:11.5px;border-radius:8px}
.banner{display:none;padding:8px 18px;font-size:12.5px;font-weight:600;border-bottom:1px solid rgba(255,255,255,.06)}
.banner.warn{display:flex;align-items:center;gap:8px;background:rgba(120,53,15,.42);color:#fde68a}
.banner.danger{display:flex;align-items:center;gap:8px;background:rgba(136,19,55,.52);color:#fecdd3}
.banner.info{display:flex;align-items:center;gap:8px;background:rgba(12,74,110,.32);color:#bae6fd}
.stats-bar{display:flex;align-items:center;gap:14px;flex-wrap:wrap;padding:8px 18px;background:rgba(14,21,37,.86);border-bottom:1px solid var(--line);font-size:12px}
.lvl-box{display:flex;align-items:center;gap:9px;min-width:190px}
.lvl-num{background:linear-gradient(135deg,#38bdf8,#6366f1);color:#06101e;font-weight:900;font-size:12.5px;padding:3px 10px;border-radius:8px;box-shadow:0 2px 10px rgba(56,189,248,.28)}
.lvl-meta{display:flex;flex-direction:column;gap:3px;flex:1;min-width:95px}
.lvl-bar{height:5px;background:#0b111f;border-radius:999px;overflow:hidden;border:1px solid rgba(255,255,255,.05)}
.lvl-bar > i{display:block;height:100%;background:linear-gradient(90deg,#38bdf8,#6366f1,#10b981)}
.stat-grades{display:flex;align-items:center;gap:7px;flex-wrap:wrap}
.stat-pill{display:inline-flex;align-items:center;gap:5px;padding:3px 9px;border-radius:999px;background:#0b111f;border:1px solid var(--line);font-weight:700}
.stat-pill b.p{color:var(--plat)}.stat-pill b.g{color:var(--gold)}.stat-pill b.s{color:var(--silver)}.stat-pill b.b{color:var(--bronze)}
.stats-bar .spacer{flex:1}
.main{display:grid;grid-template-columns:400px 1fr;gap:14px;padding:14px 18px;flex:1;min-height:0}
@media(max-width:960px){.main{grid-template-columns:1fr;height:auto;overflow:auto}.app{height:auto}}
.card{display:flex;flex-direction:column;background:rgba(15,22,36,.92);border:1px solid var(--line);border-radius:16px;overflow:hidden;min-height:0;box-shadow:0 12px 32px rgba(0,0,0,.32)}
.card-head{display:flex;align-items:center;gap:8px;padding:12px 14px;border-bottom:1px solid var(--line);background:rgba(18,26,44,.9);flex-wrap:wrap}
.card-title{font-size:14.5px;font-weight:750;margin-right:auto;display:flex;align-items:center;gap:9px;min-width:0}
.game-head-cover{width:44px;height:44px;border-radius:10px;object-fit:cover;border:1px solid rgba(56,189,248,.35);background:#0b111f;flex-shrink:0}
.plat-tabs{display:grid;grid-template-columns:1fr 1fr;gap:7px;width:100%;margin-bottom:4px;background:#0b111f;padding:4px;border-radius:11px;border:1px solid var(--line)}
.plat-tab{padding:6px 10px;border-radius:8px;font-size:12.5px;font-weight:750;background:transparent;border:1px solid transparent;color:var(--muted);cursor:pointer;text-align:center;transition:all .15s}
.plat-tab:hover{color:#fff}
.plat-tab.active{background:linear-gradient(135deg,#0284c7,#4f46e5);border-color:rgba(125,211,252,.45);color:#fff;box-shadow:0 2px 10px rgba(56,189,248,.22)}
.plat-tab.ps4.active{background:linear-gradient(135deg,#0369a1,#0ea5e9);border-color:rgba(125,211,252,.5);color:#fff}
.game-controls{display:flex;gap:7px;width:100%;margin-top:4px;align-items:center}
.game-controls input[type=search]{flex:1;min-width:0}
.game-controls select{max-width:146px;font-size:12px;padding:6px 7px}
.scroll{overflow-y:auto;flex:1;min-height:0}
.game-item{display:flex;align-items:center;gap:11px;padding:10px 13px;border-bottom:1px solid rgba(36,50,77,.55);cursor:pointer;transition:background .12s}
.game-item:hover{background:rgba(56,189,248,.07)}
.game-item.active{background:linear-gradient(90deg,rgba(56,189,248,.16),rgba(99,102,241,.07));box-shadow:inset 3px 0 0 var(--accent)}
.g-cover{width:50px;height:50px;border-radius:10px;border:1px solid rgba(56,189,248,.25);background:#0b111f;display:flex;align-items:center;justify-content:center;overflow:hidden;flex-shrink:0}
.g-cover img{width:100%;height:100%;object-fit:cover;display:block}
.g-body{flex:1;min-width:0;display:flex;flex-direction:column;gap:4px}
.game-name{font-weight:700;font-size:13.5px;line-height:1.25;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.game-sub{display:flex;align-items:center;gap:5px;font-size:11px;color:var(--muted);flex-wrap:wrap}
.bar{height:4px;background:#0b111f;border-radius:999px;overflow:hidden;margin-top:2px}
.bar > i{display:block;height:100%;background:linear-gradient(90deg,#38bdf8,#10b981)}
.filters{display:flex;gap:5px;align-items:center;flex-wrap:wrap;width:100%;padding-top:4px}
.pill{padding:3px 10px;border-radius:999px;font-size:11.5px;background:#0b111f;border:1px solid var(--line);color:var(--muted);cursor:pointer;font-weight:600;user-select:none;transition:all .12s}
.pill:hover{border-color:var(--line-hi);color:#fff}
.pill.active{background:rgba(56,189,248,.2);border-color:var(--accent);color:#e0f2fe}
.pill-sep{width:1px;height:16px;background:var(--line);margin:0 3px}
.group-hdr{padding:6px 14px;font-size:11px;font-weight:800;letter-spacing:.6px;text-transform:uppercase;color:var(--accent-hi);background:rgba(11,17,31,.95);border-bottom:1px solid var(--line);position:sticky;top:0;z-index:1}
.trop-row{display:grid;grid-template-columns:24px 44px 1fr 82px 124px 122px;align-items:center;gap:10px;padding:9px 14px;border-bottom:1px solid rgba(36,50,77,.42);transition:background .1s}
@media(max-width:760px){.trop-row{grid-template-columns:24px 40px 1fr 74px}.hide-sm{display:none}}
.trop-row:hover{background:rgba(56,189,248,.05)}
.trop-row.earned{background:rgba(16,185,129,.055)}
.trop-row input[type=checkbox]{width:18px;height:18px;accent-color:var(--accent);cursor:pointer}
.trop-row input[type=checkbox].unlocked-cb{accent-color:var(--ok);opacity:1;cursor:default}
.t-icon{width:42px;height:42px;border-radius:10px;border:1px solid rgba(148,163,184,.25);background:#0b111f;display:flex;align-items:center;justify-content:center;overflow:hidden;flex-shrink:0}
.t-icon img{width:100%;height:100%;object-fit:cover;display:block}
.t-icon.plat{border-color:rgba(224,242,254,.55);box-shadow:0 0 10px rgba(56,189,248,.16)}
.t-icon.gold{border-color:rgba(251,191,36,.5)}
.t-icon.silver{border-color:rgba(203,213,225,.42)}
.t-icon.bronze{border-color:rgba(224,159,109,.48)}
.trop-name{font-weight:700;font-size:13.5px;display:flex;align-items:center;gap:6px;flex-wrap:wrap}
.trop-detail{font-size:12px;color:var(--muted);margin-top:2px;line-height:1.32}
.spoiler{filter:blur(5px);cursor:pointer;user-select:none;transition:filter .16s}
.spoiler.revealed,.spoiler:hover{filter:none;user-select:auto}
.trop-date{font-size:11.5px;color:var(--muted);text-align:right;font-variant-numeric:tabular-nums}
.actions{display:flex;gap:8px;flex-wrap:wrap;align-items:center;padding:11px 14px;border-top:1px solid var(--line);background:rgba(11,16,28,.92)}
.actions .spacer{flex:1}
footer{display:flex;align-items:center;gap:10px;padding:8px 18px;background:rgba(11,16,28,.95);border-top:1px solid var(--line);font-size:12.5px;color:var(--muted);min-height:36px}
footer .msg{color:var(--text);flex:1}
footer .msg.err{color:#fb7185}
footer .msg.ok{color:#34d399}
.empty{padding:42px 22px;text-align:center;color:var(--muted);font-size:13.5px}
.modal-bg{display:none;position:fixed;inset:0;background:rgba(3,6,12,.8);align-items:center;justify-content:center;padding:18px;z-index:50;backdrop-filter:blur(6px)}
.modal-bg.open{display:flex}
.modal{background:var(--bg2);border:1px solid rgba(56,189,248,.4);border-radius:16px;max-width:560px;width:100%;max-height:90vh;display:flex;flex-direction:column;padding:20px;box-shadow:0 24px 64px rgba(0,0,0,.72)}
.modal.wide{max-width:900px}
.modal-head{display:flex;align-items:center;gap:10px;margin-bottom:13px}
.modal-head h3{font-size:17px;font-weight:800;margin-right:auto}
.modal p{font-size:13.5px;color:#e2e8f0;line-height:1.45;margin-bottom:10px;white-space:pre-line}
.modal .mwarn{background:rgba(120,53,15,.42);border:1px solid rgba(245,158,11,.45);color:#fde68a;border-radius:10px;padding:10px 12px;font-size:12.5px;margin-bottom:12px;line-height:1.4}
.modal-body{overflow-y:auto;flex:1;min-height:0}
.modal-btns{display:flex;justify-content:flex-end;gap:8px;margin-top:12px;flex-wrap:wrap}
.tabs{display:flex;gap:6px;border-bottom:1px solid var(--line);margin-bottom:13px;flex-wrap:wrap}
.tab{padding:7px 14px;border-radius:9px 9px 0 0;background:transparent;border:1px solid transparent;border-bottom:none;color:var(--muted);font-weight:700;font-size:13px}
.tab.active{background:var(--panel2);border-color:var(--line);color:#e0f2fe}
.tbl-row{display:flex;align-items:center;gap:11px;padding:10px 12px;background:#0b111f;border:1px solid var(--line);border-radius:11px;margin-bottom:8px;flex-wrap:wrap}
.tbl-row .grow{flex:1;min-width:210px}
.tbl-row .title{font-weight:700;font-size:13.5px;display:flex;align-items:center;gap:6px;flex-wrap:wrap}
.tbl-row .game-tag{color:#7dd3fc;font-size:12.5px;font-weight:700;margin-top:2px}
.tbl-row .sub{font-size:11.5px;color:var(--muted);margin-top:2px;font-family:ui-monospace,Consolas,monospace}
.box{background:#0b111f;border:1px solid var(--line);border-radius:11px;padding:13px;margin-bottom:10px}
.box h4{font-size:13px;margin-bottom:7px;color:#e0f2fe}
.row-inline{display:flex;align-items:center;gap:8px;flex-wrap:wrap}
pre.logbox{background:#05080f;border:1px solid var(--line);border-radius:9px;padding:10px;font-size:11.5px;line-height:1.45;color:#cbd5e1;white-space:pre-wrap;word-break:break-word;max-height:280px;overflow-y:auto;font-family:ui-monospace,Consolas,monospace}
.gp-hint{font-size:11px;color:var(--muted);display:none}
.gp-hint.on{display:inline}
.toggle-chip{display:inline-flex;align-items:center;gap:5px;padding:4px 9px;border-radius:8px;background:#0b111f;border:1px solid var(--line);font-size:12px;cursor:pointer;user-select:none}
.toggle-chip input{accent-color:var(--accent)}
</style>
</head>
<body>
<div class="app">
  <header>
    <div class="brand">
      <img class="brand-logo" src="/logo.png" alt="TrophyVault">
      <div>TrophyVault <span class="brand-sub">PS5 Trophy Studio</span><div class="meta" id="sysMeta">Connecting...</div></div>
    </div>
    <div class="user-box">
      <label for="userSel">User:</label>
      <select id="userSel"></select>
      <span id="userBadge"></span>
    </div>
    <button id="btnBackups" title="Backup Manager, USB, Upload/Download (Triangle)">Backups <span id="backupCountBadge" class="badge b-info" style="margin-left:3px">0</span></button>
    <button id="btnBackupAll" disabled>Back up all</button>
    <button id="btnDiag" title="Diagnostics &amp; Log Viewer (Square)">Logs</button>
    <button id="btnRefresh">Refresh</button>
    <button id="btnStop" class="danger">Stop payload</button>
  </header>

  <div class="banner" id="runningBanner"></div>
  <div class="banner" id="psnBanner"></div>

  <div class="stats-bar" id="statsBar">
    <div class="lvl-box">
      <span class="lvl-num" id="statLevel">Lv —</span>
      <div class="lvl-meta">
        <span id="statPct">0% overall</span>
        <div class="lvl-bar"><i id="statLvlBar" style="width:0%"></i></div>
      </div>
    </div>
    <div class="stat-grades">
      <span class="stat-pill"><b class="p">&#9733;</b> <span id="statPlat">0</span></span>
      <span class="stat-pill"><b class="g">&#9679;</b> <span id="statGold">0</span></span>
      <span class="stat-pill"><b class="s">&#9679;</b> <span id="statSilver">0</span></span>
      <span class="stat-pill"><b class="b">&#9679;</b> <span id="statBronze">0</span></span>
      <span class="meta" id="statTotals">0 / 0 trophies</span>
    </div>
    <span class="spacer"></span>
    <span class="meta" id="backupSummary"></span>
    <button class="sm" id="btnExportJson" disabled>Export JSON</button>
    <button class="sm" id="btnExportCsv" disabled>Export CSV</button>
  </div>

  <div class="main">
    <section class="card" id="paneGames">
      <div class="card-head">
        <div class="card-title"><span>PS5 Games</span> <span class="meta" id="gamesCount"></span></div>
        <div class="game-controls">
          <input id="gameSearch" type="search" placeholder="Search title, NPWR, PPSA...">
          <select id="gameSort" title="Sort games">
            <option value="title">Sort: Name</option>
            <option value="pct_desc">Sort: % High</option>
            <option value="pct_asc">Sort: % Low</option>
            <option value="recent">Sort: Recent</option>
            <option value="earned">Sort: Earned</option>
            <option value="backup">Sort: Backups</option>
          </select>
        </div>
        <div class="filters" id="gameFilterBar">
          <span class="pill active" data-gf="all">All</span>
          <span class="pill" data-gf="incomplete">Incomplete</span>
          <span class="pill" data-gf="complete">100%</span>
          <span class="pill" data-gf="backup">Backed up</span>
          <span class="pill" data-gf="issues">Different</span>
        </div>
      </div>
      <div class="scroll" id="gamesList"><div class="empty">Loading users...</div></div>
    </section>

    <section class="card" id="paneTrophies">
      <div class="card-head">
        <div class="card-title" id="gameHeadingWrap">
          <img id="gameHeadCover" class="game-head-cover" style="display:none" alt="">
          <div style="min-width:0">
            <div id="gameHeading" style="white-space:nowrap;overflow:hidden;text-overflow:ellipsis">Select a game</div>
            <div class="meta" id="gameSubMeta"></div>
          </div>
        </div>
        <div class="row-inline">
          <select id="langSel" style="display:none;max-width:130px;font-size:12px;padding:4px 7px" title="Trophy metadata language"></select>
          <label class="toggle-chip" title="Reveal hidden/secret trophy descriptions">
            <input type="checkbox" id="chkShowHidden"> Hidden
          </label>
          <button class="sm" id="btnGameSnaps" disabled>Snapshots</button>
          <button class="sm" id="btnGameDownload" disabled>Download .DAT</button>
          <button class="sm" id="btnGameUpload" disabled>Upload .DAT</button>
        </div>
        <div class="filters" id="filterBar">
          <span class="pill active" data-f="all">All</span>
          <span class="pill" data-f="locked">Locked</span>
          <span class="pill" data-f="earned">Unlocked</span>
          <span class="pill" data-f="own">Only on PS5</span>
          <span class="pill-sep"></span>
          <span class="pill active" data-gr="0">All grades</span>
          <span class="pill" data-gr="1">Plat</span>
          <span class="pill" data-gr="2">Gold</span>
          <span class="pill" data-gr="3">Silver</span>
          <span class="pill" data-gr="4">Bronze</span>
          <select id="groupSel" style="display:none;margin-left:auto;font-size:11.5px;padding:3px 6px"></select>
        </div>
      </div>
      <div class="scroll" id="trophyList"><div class="empty">Choose a game on the left to inspect and unlock trophies.</div></div>
      <div class="actions">
        <button id="btnSelLocked" disabled>Select all locked</button>
        <button id="btnClearSel" disabled>Clear selection</button>
        <span class="spacer"></span>
        <button id="btnUnlockSel" class="primary" disabled>Unlock selected</button>
        <button id="btnUnlockAll" class="primary" disabled>Unlock all</button>
        <button id="btnRestore" class="danger" disabled>Restore original</button>
      </div>
    </section>
  </div>

  <footer>
    <span class="msg" id="statusMsg">Ready. Close the game completely before unlocking trophies.</span>
    <span class="gp-hint" id="gpHint">Controller: D-Pad Move &middot; L1/R1 Pane/Tab &middot; X Select &middot; O Close &middot; &#9651; Backups &middot; &#9633; Logs</span>
    <span class="meta" id="backupHint"></span>
  </footer>
</div>

<!-- Confirm modal -->
<div class="modal-bg" id="modalBg">
  <div class="modal">
    <div class="modal-head"><h3 id="modalTitle">Confirm</h3></div>
    <p id="modalBody"></p>
    <div class="mwarn" id="modalWarn" style="display:none"></div>
    <div id="modalRandBox" class="box" style="display:none;margin-bottom:12px">
      <label class="toggle-chip" style="border:none;background:transparent;padding:0;font-weight:700;color:#7dd3fc">
        <input type="checkbox" id="modalRandChk"> <span id="modalRandLabel">Randomize unlock dates (Platinum always last)</span>
      </label>
      <div id="modalRandDates" class="row-inline" style="margin-top:9px;display:none">
        <label class="meta">From: <input type="date" id="modalRandFrom" style="background:#05080f;color:#e2e8f0;border:1px solid var(--line);border-radius:7px;padding:4px 7px;font-size:12px"></label>
        <label class="meta">To: <input type="date" id="modalRandTo" style="background:#05080f;color:#e2e8f0;border:1px solid var(--line);border-radius:7px;padding:4px 7px;font-size:12px"></label>
      </div>
      <div id="modalCustomWrap" style="margin-top:9px;display:none">
        <div class="row-inline">
          <label class="toggle-chip" style="border:none;background:transparent;padding:0;font-size:12px;color:#e2e8f0">
            <input type="checkbox" id="modalCustomChk"> Exact date/time:
          </label>
          <input type="datetime-local" id="modalCustomDt" step="1" style="background:#05080f;color:#e2e8f0;border:1px solid var(--line);border-radius:7px;padding:4px 7px;font-size:12px">
          <button type="button" class="sm" id="modalPickRand">Pick random</button>
        </div>
      </div>
    </div>
    <div class="modal-btns">
      <button id="modalCancel">Cancel</button>
      <button id="modalOk" class="primary">Confirm</button>
    </div>
  </div>
</div>

<!-- Backup Manager Modal (No. 3 Focus) -->
<div class="modal-bg" id="backupModalBg">
  <div class="modal wide">
    <div class="modal-head">
      <h3>Backup Manager, USB &amp; File Transfer</h3>
      <span class="meta" id="bmUsage"></span>
      <button class="sm" id="bmClose">Close</button>
    </div>
    <div class="tabs" id="bmTabs">
      <button class="tab active" data-tab="game">This Game</button>
      <button class="tab" data-tab="all">All Backups</button>
      <button class="tab" data-tab="usb">USB Drives</button>
      <button class="tab" data-tab="transfer">Download / Upload</button>
    </div>
    <div class="modal-body" id="bmContent"></div>
  </div>
</div>

<!-- Diagnostics & Log Viewer Modal (No. 4) -->
<div class="modal-bg" id="diagModalBg">
  <div class="modal wide">
    <div class="modal-head">
      <h3>Diagnostics &amp; Log Viewer</h3>
      <button class="sm" id="diagRefresh">Refresh</button>
      <button class="sm" id="diagCopy">Copy log</button>
      <button class="sm" id="diagClose">Close</button>
    </div>
    <div class="modal-body" id="diagContent"></div>
  </div>
</div>

<script>
const state = {
  users: [], user: null, linked: false,
  games: [], game: null,
  platform: 'ps5',
  gameFilter: 'all', gameSort: 'title',
  filter: 'all', gradeFilter: 0, groupFilter: -1,
  showHidden: localStorage.getItem('ps5tu_hidden') === '1',
  lang: localStorage.getItem('ps5tu_lang') || '',
  selected: new Set(), plannedDates: {}, busy: false,
  runningPpsa: '', runningApp: '', anyGameRunning: false,
  backupStats: { bytes: 0, snapshots: 0, files: 0, originals: 0 },
  bmTab: 'game',
  uploadFile: null, uploadInfo: null,
  usbSelected: '',
  lastLogs: ''
};
const $ = id => document.getElementById(id);

function esc(s) {
  return String(s == null ? '' : s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
}
function fmtBytes(b) {
  b = Number(b || 0);
  if (b < 1024) return b + ' B';
  if (b < 1048576) return (b / 1024).toFixed(1) + ' KB';
  if (b < 1073741824) return (b / 1048576).toFixed(2) + ' MB';
  return (b / 1073741824).toFixed(2) + ' GB';
}
function fmtDateUnix(sec) {
  if (!sec) return '';
  try { return new Date(sec * 1000).toLocaleString(); } catch { return ''; }
}
function setStatus(msg, kind='') {
  const el = $('statusMsg');
  el.textContent = msg;
  el.className = 'msg' + (kind ? ' ' + kind : '');
}
function trophySvg(grade) {
  const col = grade===1?'#a5f3fc':grade===2?'#fcd34d':grade===3?'#d1d5db':grade===4?'#d99a6c':'#60a5fa';
  return `<svg width="24" height="24" viewBox="0 0 24 24" fill="${col}" aria-hidden="true"><path d="M19 5h-2V3H7v2H5c-1.1 0-2 .9-2 2v1c0 2.55 1.92 4.63 4.39 4.94A5.01 5.01 0 0 0 11 15.9V19H7v2h10v-2h-4v-3.1a5.01 5.01 0 0 0 3.61-2.96C19.08 12.63 21 10.55 21 8V7c0-1.1-.9-2-2-2zM5 8V7h2v3.82C5.84 10.4 5 9.3 5 8zm14 0c0 1.3-.84 2.4-2 2.82V7h2v1z"/></svg>`;
}
function onIconErr(img, grade) {
  img.onerror = null;
  const p = img.parentElement;
  if (p) p.innerHTML = trophySvg(grade);
}
function userLabel(u) {
  if (!u) return '';
  if (u.hasDisplayName && u.displayName && u.displayName !== u.id) return `${u.displayName} (${u.id})`;
  return `User ${u.id}`;
}
function userShort(u) {
  if (!u) return '';
  return (u.hasDisplayName && u.displayName) ? u.displayName : u.id;
}
async function api(url, opts) {
  const r = await fetch(url, opts);
  const d = await r.json();
  if (!r.ok || !d.ok) throw new Error(d.error || ('HTTP ' + r.status));
  return d;
}
function ask(title, body, warn, okText='Confirm', danger=false) {
  return new Promise(res => {
    $('modalTitle').textContent = title;
    $('modalBody').textContent = body;
    $('modalRandBox').style.display = 'none';
    if (warn) { $('modalWarn').textContent = warn; $('modalWarn').style.display = 'block'; }
    else { $('modalWarn').style.display = 'none'; }
    const okBtn = $('modalOk');
    okBtn.textContent = okText;
    okBtn.className = danger ? 'danger' : 'primary';
    $('modalBg').classList.add('open');
    const done = v => {
      $('modalBg').classList.remove('open');
      okBtn.onclick = null; $('modalCancel').onclick = null;
      res(v);
    };
    okBtn.onclick = () => done(true);
    $('modalCancel').onclick = () => done(false);
  });
}
function fmtDateInput(d) {
  const pad = n => String(n).padStart(2, '0');
  return `${d.getFullYear()}-${pad(d.getMonth()+1)}-${pad(d.getDate())}`;
}
function fmtDateTimeInput(d) {
  const pad = n => String(n).padStart(2, '0');
  return `${d.getFullYear()}-${pad(d.getMonth()+1)}-${pad(d.getDate())}T${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
}
function askUnlockOptions(title, body, warn, okText, danger, isSingle, defaultRandom, existingSec) {
  return new Promise(res => {
    $('modalTitle').textContent = title;
    $('modalBody').textContent = body;
    if (warn) { $('modalWarn').textContent = warn; $('modalWarn').style.display = 'block'; }
    else { $('modalWarn').style.display = 'none'; }
    const now = new Date();
    const fromDef = new Date(now.getTime() - 60 * 86400 * 1000);
    $('modalRandBox').style.display = 'block';
    $('modalRandLabel').textContent = isSingle ? 'Randomize unlock date for this trophy' : 'Randomize unlock dates for these trophies (Platinum always last)';
    $('modalRandFrom').value = fmtDateInput(fromDef);
    $('modalRandTo').value = fmtDateInput(now);
    $('modalRandTo').max = fmtDateInput(now);
    $('modalRandChk').checked = !!defaultRandom;
    $('modalCustomWrap').style.display = isSingle ? 'block' : 'none';
    $('modalCustomChk').checked = !!(isSingle && existingSec && !defaultRandom);
    $('modalCustomDt').value = fmtDateTimeInput(existingSec ? new Date(existingSec * 1000) : now);
    const sync = () => {
      const r = $('modalRandChk').checked;
      $('modalRandDates').style.display = r ? 'flex' : 'none';
      if (isSingle) {
        if (r) $('modalCustomChk').checked = false;
        $('modalCustomDt').disabled = !$('modalCustomChk').checked;
      }
    };
    $('modalRandChk').onchange = sync;
    $('modalCustomChk').onchange = () => { if ($('modalCustomChk').checked) $('modalRandChk').checked = false; sync(); };
    $('modalPickRand').onclick = () => {
      const s = new Date(($('modalRandFrom').value || fmtDateInput(fromDef)) + 'T00:00:00').getTime();
      const eRaw = new Date(($('modalRandTo').value || fmtDateInput(now)) + 'T23:59:59').getTime();
      const e = Math.min(eRaw, Date.now() - 60000);
      const pick = s < e ? new Date(s + Math.random() * (e - s)) : new Date();
      $('modalCustomDt').value = fmtDateTimeInput(pick);
      $('modalRandChk').checked = false;
      $('modalCustomChk').checked = true;
      sync();
    };
    sync();

    const okBtn = $('modalOk');
    okBtn.textContent = okText;
    okBtn.className = danger ? 'danger' : 'primary';
    $('modalBg').classList.add('open');
    const done = v => {
      $('modalBg').classList.remove('open');
      $('modalRandBox').style.display = 'none';
      okBtn.onclick = null; $('modalCancel').onclick = null;
      res(v);
    };
    okBtn.onclick = () => {
      const randomize = $('modalRandChk').checked;
      let rangeStart = 0, rangeEnd = 0, customSec = 0;
      if (randomize) {
        const sv = $('modalRandFrom').value;
        const ev = $('modalRandTo').value;
        if (sv) rangeStart = Math.floor(new Date(sv + 'T00:00:00').getTime() / 1000);
        if (ev) rangeEnd = Math.floor(Math.min(new Date(ev + 'T23:59:59').getTime(), Date.now()) / 1000);
      } else if (isSingle && $('modalCustomChk').checked && $('modalCustomDt').value) {
        customSec = Math.floor(new Date($('modalCustomDt').value).getTime() / 1000);
      }
      done({ ok: true, randomize, rangeStart, rangeEnd, customSec });
    };
    $('modalCancel').onclick = () => done(null);
  });
}
function gradeClass(g) { return g===1?'b-plat':g===2?'b-gold':g===3?'b-silver':'b-bronze'; }

// Sony PS5 Trophy Level formula (Oct 2020)
function calcTrophyLevel(pts) {
  const brackets = [
    [99, 60], [100, 90], [100, 450], [100, 900], [100, 1350],
    [100, 1800], [100, 2250], [100, 2700], [100, 3150], [99, 3600]
  ];
  let level = 1, rem = pts;
  for (const [steps, cost] of brackets) {
    const cap = steps * cost;
    if (rem >= cap) { rem -= cap; level += steps; }
    else {
      const add = Math.floor(rem / cost);
      level += add;
      rem -= add * cost;
      return { level: Math.min(999, level), pct: Math.min(100, Math.round(rem * 100 / cost)) };
    }
  }
  return { level: 999, pct: 100 };
}

function renderStats() {
  let ep=0, eg=0, es=0, eb=0, earned=0, total=0;
  for (const g of state.games) {
    if ((g.platform || 'ps5') !== 'ps5') continue;
    ep += g.earnedPlat || 0;
    eg += g.earnedGold || 0;
    es += g.earnedSilver || 0;
    eb += g.earnedBronze || 0;
    earned += g.earned || 0;
    total += g.total || 0;
  }
  const pts = ep * 300 + eg * 90 + es * 30 + eb * 15;
  const lv = calcTrophyLevel(pts);
  const overall = total ? Math.round(earned * 100 / total) : 0;
  $('statLevel').textContent = `Lv ${lv.level}`;
  $('statLvlBar').style.width = `${lv.pct}%`;
  $('statPct').textContent = `${overall}% overall (${lv.pct}% to Lv ${Math.min(999, lv.level + 1)})`;
  $('statPlat').textContent = ep;
  $('statGold').textContent = eg;
  $('statSilver').textContent = es;
  $('statBronze').textContent = eb;
  $('statTotals').textContent = `${earned} / ${total} trophies`;
  $('backupCountBadge').textContent = state.backupStats.snapshots;
  $('backupSummary').textContent = `Backups: ${state.backupStats.snapshots} folders (${state.backupStats.files} files · ${fmtBytes(state.backupStats.bytes)})`;
  $('btnExportJson').disabled = !state.user || state.games.length === 0;
  $('btnExportCsv').disabled = !state.user || state.games.length === 0;
}

function renderRunningBanner() {
  const bn = $('runningBanner');
  const g = state.game;
  if (g && g.isRunning) {
    bn.className = 'banner danger';
    bn.textContent = `SAFETY ALERT: ${g.title} (${g.ppsa}) appears to be RUNNING on the PS5! Close the game completely before unlocking or restoring.`;
  } else if (state.anyGameRunning) {
    bn.className = 'banner warn';
    const what = state.runningPpsa ? `${state.runningPpsa} (${state.runningApp || 'eboot.bin'})` : (state.runningApp || 'A game');
    bn.textContent = `Active app detected: ${what}. Make sure the target game is completely closed before editing its trophy file.`;
  } else {
    bn.className = 'banner';
    bn.textContent = '';
  }
}

function updateButtons() {
  const g = state.game;
  const isPs4 = !!g && g.platform === 'ps4';
  const canWrite = !!g && !isPs4 && g.packsFit && !state.busy;
  const lockedCount = g ? g.trophies.filter(t => !t.earned).length : 0;
  $('btnBackupAll').disabled = state.busy || !state.games.some(x => (x.platform || 'ps5') === 'ps5');
  $('btnSelLocked').disabled = !canWrite || lockedCount === 0;
  $('btnClearSel').disabled = state.busy || state.selected.size === 0;
  $('btnUnlockSel').disabled = !canWrite || state.selected.size === 0;
  $('btnUnlockAll').disabled = !canWrite || lockedCount === 0;
  $('btnRestore').disabled = state.busy || !g || isPs4 || !g.hasOriginal;
  $('btnGameSnaps').disabled = !g || isPs4;
  $('btnGameDownload').disabled = !g || isPs4;
  $('btnGameUpload').disabled = !g || isPs4;
  $('btnUnlockSel').textContent = state.selected.size > 0 ? `Unlock selected (${state.selected.size})` : 'Unlock selected';
}

function renderUserBadge() {
  const u = state.user;
  if (!u) { $('userBadge').innerHTML = ''; $('psnBanner').className = 'banner'; return; }
  let b = '';
  if (u.isInitial) b += '<span class="badge b-info">Active</span> ';
  if (state.linked || u.hasPsnTrophies) b += '<span class="badge b-warn">PSN trophies</span>';
  else if (u.hasNpAccount) b += '<span class="badge b-warn">PSN account</span>';
  else b += '<span class="badge b-ok">Local</span>';
  $('userBadge').innerHTML = b;

  const bn = $('psnBanner');
  if (state.linked || u.hasPsnTrophies) {
    bn.className = 'banner warn';
    bn.textContent = `Warning: ${userShort(u)} has trophies synced on PSN. New unlocks stay on this PS5 only (not queued for PSN). Restore original before going online.`;
  } else if (u.hasNpAccount) {
    bn.className = 'banner warn';
    bn.textContent = `Warning: ${userShort(u)} is linked to a PSN account. Keep this console offline or restore originals before going online.`;
  } else {
    bn.className = 'banner info';
    bn.textContent = `Viewing ${userLabel(u)} — Local user (no PSN trophies detected). Originals are backed up automatically before any edit.`;
  }
}

function getFilteredSortedGames() {
  const q = $('gameSearch').value.trim().toLowerCase();
  let list = state.games.filter(g => {
    const gp = g.platform || 'ps5';
    if (gp !== state.platform) return false;
    if (q && !g.title.toLowerCase().includes(q) && !g.set.toLowerCase().includes(q) && !(g.ppsa||'').toLowerCase().includes(q)) return false;
    if (state.gameFilter === 'incomplete') return g.total > 0 && g.earned < g.total;
    if (state.gameFilter === 'complete') return g.total > 0 && g.earned >= g.total;
    if (state.gameFilter === 'backup') return g.hasOriginal || g.snapshotCount > 0;
    if (state.gameFilter === 'issues') return gp === 'ps5' && !g.understood;
    return true;
  });
  const s = state.gameSort;
  list = list.slice().sort((a, b) => {
    const pa = a.total ? a.earned / a.total : 0;
    const pb = b.total ? b.earned / b.total : 0;
    if (s === 'pct_desc') return pb - pa || a.title.localeCompare(b.title);
    if (s === 'pct_asc') return pa - pb || a.title.localeCompare(b.title);
    if (s === 'recent') return (b.mtime || 0) - (a.mtime || 0);
    if (s === 'earned') return (b.earned || 0) - (a.earned || 0) || a.title.localeCompare(b.title);
    if (s === 'backup') return (b.snapshotCount || 0) - (a.snapshotCount || 0) || a.title.localeCompare(b.title);
    return a.title.localeCompare(b.title);
  });
  return list;
}

function renderGames() {
  const list = getFilteredSortedGames();
  const platTotal = state.games.filter(g => (g.platform || 'ps5') === 'ps5').length;
  $('gamesCount').textContent = `(${list.length}/${platTotal})`;
  if (list.length === 0) {
    $('gamesList').innerHTML = `<div class="empty">${platTotal ? 'No games match your filter.' : 'No PS5 trophy files found for this user.'}</div>`;
    return;
  }
  $('gamesList').innerHTML = list.map(g => {
    const platName = g.platform || 'ps5';
    const isPs4 = platName === 'ps4';
    const pct = g.total ? Math.round(g.earned * 100 / g.total) : 0;
    const active = state.game && state.game.set === g.set && (state.game.platform || 'ps5') === platName ? ' active' : '';
    const okBadge = isPs4 ? '<span class="badge b-info">PS4 · View</span>' : (g.understood ? '<span class="badge b-ok">OK</span>' : '<span class="badge b-warn">Diff</span>');
    const plat = g.platinumEarned ? '<span class="badge b-plat">PLAT</span>' : '';
    const run = g.isRunning ? '<span class="badge b-danger">RUNNING</span>' : '';
    const snap = !isPs4 && g.snapshotCount > 0 ? `<span class="badge b-info">Bkp &times;${g.snapshotCount}</span>` : (!isPs4 && g.hasOriginal ? '<span class="badge b-info">Backup</span>' : '');
    const ppsa = g.ppsa ? `<span>${esc(g.ppsa)}</span>` : '';
    const subCount = isPs4 ? `${g.total} trophies` : `${g.earned}/${g.total} (${pct}%)`;
    return `<div class="game-item${active}" tabindex="0" data-set="${esc(g.set)}" data-plat="${esc(platName)}">
      <div class="g-cover"><img src="/api/icon?set=${encodeURIComponent(g.set)}&platform=${encodeURIComponent(platName)}" loading="lazy" alt="" onerror="onIconErr(this,0)"></div>
      <div class="g-body">
        <div class="game-name" title="${esc(g.title)}">${esc(g.title)}</div>
        <div class="game-sub"><span>${subCount}</span><span>${esc(g.set)}</span>${ppsa}${okBadge}${plat}${run}${snap}</div>
        ${isPs4 ? '' : `<div class="bar"><i style="width:${pct}%"></i></div>`}
      </div>
    </div>`;
  }).join('');
  $('gamesList').querySelectorAll('.game-item').forEach(el => {
    el.onclick = () => selectGame(el.dataset.set, undefined, el.dataset.plat);
  });
}

function renderTrophies() {
  const g = state.game;
  if (!g) {
    $('gameHeadCover').style.display = 'none';
    $('gameHeading').textContent = 'Select a game';
    $('gameSubMeta').textContent = '';
    $('langSel').style.display = 'none';
    $('groupSel').style.display = 'none';
    $('trophyList').innerHTML = '<div class="empty">Choose a game on the left to inspect and unlock trophies.</div>';
    updateButtons(); return;
  }

  const gPlat = g.platform || 'ps5';
  const isPs4 = gPlat === 'ps4';
  $('gameHeadCover').src = `/api/icon?set=${encodeURIComponent(g.set)}&platform=${encodeURIComponent(gPlat)}`;
  $('gameHeadCover').style.display = 'block';
  $('gameHeadCover').onerror = () => { $('gameHeadCover').style.display = 'none'; };

  const earned = g.trophies.filter(t => t.earned).length;
  $('gameHeading').textContent = g.title;
  const metaParts = [isPs4 ? `PS4 · ${g.trophies.length} trophies` : `${earned}/${g.trophies.length}`, g.set];
  if (g.ppsa) metaParts.push(g.ppsa);
  if (g.fileSize) metaParts.push(fmtBytes(g.fileSize));
  if (g.mtime) metaParts.push(fmtDateUnix(g.mtime));
  if (isPs4) metaParts.push('Read-only viewer');
  else metaParts.push(`${g.snapshotCount || 0} snapshot${g.snapshotCount===1?'':'s'}`);
  $('gameSubMeta').textContent = metaParts.join(' · ');

  // Languages
  const langs = g.languages || [];
  const ls = $('langSel');
  if (langs.length > 1) {
    ls.innerHTML = langs.map(l => `<option value="${esc(l)}"${l===g.activeLang?' selected':''}>${esc(l)}</option>`).join('');
    ls.style.display = 'inline-block';
  } else {
    ls.style.display = 'none';
  }

  // Groups
  const groups = Array.from(new Set(g.trophies.map(t => t.group))).sort((a,b) => a - b);
  const gs = $('groupSel');
  if (groups.length > 1) {
    gs.innerHTML = `<option value="-1">All groups</option>` + groups.map(gr => `<option value="${gr}"${gr===state.groupFilter?' selected':''}>${gr===0?'Base Game':'DLC Group '+gr}</option>`).join('');
    gs.style.display = 'inline-block';
  } else {
    state.groupFilter = -1;
    gs.style.display = 'none';
  }

  const list = g.trophies.filter(t => {
    if (state.filter === 'locked' && t.earned) return false;
    if (state.filter === 'earned' && !t.earned) return false;
    if (state.filter === 'own' && !t.here) return false;
    if (state.gradeFilter > 0 && t.grade !== state.gradeFilter) return false;
    if (state.groupFilter >= 0 && t.group !== state.groupFilter) return false;
    return true;
  });

  if (list.length === 0) {
    $('trophyList').innerHTML = '<div class="empty">No trophies match the current filter.</div>';
    updateButtons(); return;
  }

  let html = '';
  let lastGroup = null;
  for (const t of list) {
    if (groups.length > 1 && t.group !== lastGroup) {
      lastGroup = t.group;
      const gName = t.group === 0 ? 'Base Game' : `DLC Group ${t.group}`;
      html += `<div class="group-hdr">${esc(gName)}</div>`;
    }
    const isEarned = !!t.earned;
    const checked = (isEarned || state.selected.has(t.id)) ? 'checked' : '';
    const disabled = (isEarned || isPs4 || !g.packsFit) ? 'disabled' : '';
    const cbClass = isEarned ? ' class="unlocked-cb"' : '';
    const stClass = isPs4 ? 'b-muted' : (!isEarned ? 'b-info' : t.here ? 'b-warn' : t.waiting ? 'b-info' : 'b-ok');
    const stText = isPs4 ? 'PS4' : t.status;
    const gCls = t.grade===1?'plat':t.grade===2?'gold':t.grade===3?'silver':'bronze';
    const hideSpoiler = t.hidden && !isEarned && !state.showHidden;
    const hidBadge = t.hidden ? '<span class="badge b-muted">Hidden</span>' : '';
    const detailHtml = hideSpoiler
      ? `<div class="trop-detail spoiler" title="Click to reveal hidden trophy" onclick="this.classList.toggle('revealed')">${esc(t.detail || 'Hidden trophy')}</div>`
      : `<div class="trop-detail">${esc(t.detail)}</div>`;

    const planSec = (!isEarned && !isPs4) ? (state.plannedDates[t.id] || 0) : 0;
    const planText = planSec ? `Plan: ${new Date(planSec * 1000).toLocaleString(undefined, {year:'numeric',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit'})}` : '';
    const dateCol = (!isEarned && !isPs4 && g.packsFit)
      ? `${planText ? `<div style="color:#7dd3fc;font-size:10.5px;margin-bottom:3px">${esc(planText)}</div>` : ''}<button type="button" class="sm" data-rand-tid="${t.id}" title="Unlock this trophy with a randomized or custom date">${planSec ? 'Edit date' : 'Rand date'}</button>`
      : esc(t.date || '');

    html += `<div class="trop-row${isEarned?' earned':''}" data-tid="${t.id}">
      <input type="checkbox"${cbClass} data-id="${t.id}" ${checked} ${disabled}>
      <div class="t-icon ${gCls}"><img src="/api/icon?set=${encodeURIComponent(g.set)}&platform=${encodeURIComponent(gPlat)}&trophyId=${t.id}" loading="lazy" alt="" onerror="onIconErr(this,${t.grade})"></div>
      <div style="min-width:0">
        <div class="trop-name">${esc(t.name)} ${hidBadge}</div>
        ${detailHtml}
      </div>
      <div><span class="badge ${gradeClass(t.grade)}">${esc(t.gradeName)}</span></div>
      <div class="hide-sm"><span class="badge ${stClass}">${esc(stText)}</span></div>
      <div class="trop-date hide-sm">${dateCol}</div>
    </div>`;
  }
  $('trophyList').innerHTML = html;
  $('trophyList').querySelectorAll('input[type=checkbox]:not(.unlocked-cb)').forEach(cb => {
    cb.onchange = () => {
      const id = Number(cb.dataset.id);
      if (cb.checked) state.selected.add(id); else state.selected.delete(id);
      updateButtons();
    };
  });
  $('trophyList').querySelectorAll('button[data-rand-tid]').forEach(btn => {
    btn.onclick = ev => {
      ev.stopPropagation();
      const tid = Number(btn.dataset.randTid);
      doUnlockOne(tid, true);
    };
  });
  updateButtons();
}

async function loadStatus() {
  try {
    const d = await api('/api/status');
    state.anyGameRunning = !!d.anyGameRunning;
    state.runningPpsa = d.runningPpsa || '';
    state.runningApp = d.runningApp || '';
    state.backupStats = {
      bytes: d.backupBytes || 0,
      snapshots: d.backupSnapshots || 0,
      files: d.backupFiles || 0,
      originals: d.backupOriginals || 0
    };
    $('sysMeta').textContent = `v${d.version} · FW ${d.fw} · ${d.ip}:${d.port}` + (d.mediaShortcut ? ' · Media tile' : '') + (d.userServiceReady ? '' : ' · No UserSvc');
    $('backupHint').textContent = `Backups: ${d.backupRoot}`;
    renderRunningBanner();
    renderStats();
  } catch { $('sysMeta').textContent = 'Offline'; }
}

async function loadUsers(keepId) {
  setStatus('Reading PS5 users...');
  const d = await api('/api/users');
  state.users = d.users || [];
  const sel = $('userSel');
  if (state.users.length === 0) {
    sel.innerHTML = '<option value="">No users found</option>';
    $('gamesList').innerHTML = '<div class="empty">No users found in /user/home.</div>';
    setStatus('No users found on console.', 'err');
    return;
  }
  sel.innerHTML = state.users.map(u => {
    const tag = u.isInitial ? ' [Active]' : '';
    const gc = u.gameCount ? ` — ${u.gameCount} game${u.gameCount===1?'':'s'}` : ' — 0 games';
    return `<option value="${esc(u.id)}">${esc(userLabel(u))}${tag}${gc}</option>`;
  }).join('');
  const pick = (keepId && state.users.find(u => u.id === keepId)) || state.users[0];
  sel.value = pick.id;
  await selectUser(pick.id);
}

async function selectUser(id) {
  state.user = state.users.find(u => u.id === id) || null;
  state.game = null; state.selected.clear(); state.groupFilter = -1;
  renderUserBadge(); renderTrophies();
  $('gamesList').innerHTML = '<div class="empty">Scanning trophy files...</div>';
  setStatus(`Reading games for ${userShort(state.user)}...`);
  try {
    const d = await api('/api/games?user=' + encodeURIComponent(id));
    state.games = d.games || [];
    state.linked = !!(d.user && d.user.linked);
    state.anyGameRunning = !!d.anyGameRunning;
    state.runningPpsa = d.runningPpsa || '';
    state.runningApp = d.runningApp || '';
    state.backupStats = {
      bytes: d.backupBytes || 0,
      snapshots: d.backupSnapshots || 0,
      files: d.backupFiles || 0,
      originals: d.backupOriginals || 0
    };
    if (state.user && d.user) {
      state.user.displayName = d.user.displayName;
      state.user.hasDisplayName = d.user.hasDisplayName;
      state.user.hasNpAccount = d.user.hasNpAccount;
    }
    renderUserBadge(); renderRunningBanner(); renderStats(); renderGames(); updateButtons();
    const good = state.games.filter(g => g.understood).length;
    setStatus(`${good} of ${state.games.length} games understood for ${userShort(state.user)}.`, 'ok');
  } catch (e) { setStatus(e.message, 'err'); }
}

async function selectGame(set, forceLang, plat) {
  if (!state.user) return;
  const gPlat = plat || state.platform || 'ps5';
  state.selected.clear();
  state.plannedDates = {};
  state.groupFilter = -1;
  const lang = forceLang !== undefined ? forceLang : state.lang;
  setStatus(`Loading ${set}...`);
  try {
    const url = `/api/game?user=${encodeURIComponent(state.user.id)}&set=${encodeURIComponent(set)}&platform=${encodeURIComponent(gPlat)}` + (gPlat === 'ps5' && lang ? `&lang=${encodeURIComponent(lang)}` : '');
    const d = await api(url);
    state.game = d;
    state.anyGameRunning = !!d.anyGameRunning;
    state.runningPpsa = d.runningPpsa || '';
    state.runningApp = d.runningApp || '';
    renderRunningBanner(); renderGames(); renderTrophies();
    if (d.platform === 'ps4') setStatus(`Loaded PS4 game ${d.title} (TROPHY.TRP read-only viewer).`);
    else if (!d.understood) setStatus('This file is stored differently than expected, so editing is disabled.', 'err');
    else if (d.isRunning) setStatus(`Warning: ${d.title} is currently running! Close it before unlocking.`, 'err');
    else setStatus(`Loaded ${d.title}. Close the game before unlocking.`);
  } catch (e) { setStatus(e.message, 'err'); }
}

async function doUnlockOne(tid, defaultRandom) {
  const g = state.game, u = state.user;
  if (!g || !u) return;
  const t = g.trophies.find(x => x.id === tid);
  if (!t || t.earned) return;
  if (t.grade === 1 && g.trophies.some(x => x.group === 0 && x.grade !== 1 && !x.earned)) {
    setStatus('The platinum needs all the other trophies of the base game first.', 'err'); return;
  }
  const warn = (g.isRunning ? 'GAME APPEARS TO BE RUNNING! Close it first or changes may be overwritten.\n\n' : '') +
    ((state.linked || u.hasPsnTrophies)
      ? 'THIS USER HAS BEEN ON PSN. This trophy is unlocked on this PS5 only (not queued for PSN).'
      : 'Use a PS5 user without a PSN account. Marked as waiting for PSN.');
  const opt = await askUnlockOptions(
    'Unlock Trophy — ' + t.name,
    `Unlock "${t.name}" in ${g.title} for ${userLabel(u)}?\nMake sure the game is completely closed on the PS5.`,
    warn, 'Unlock 1', !!g.isRunning, true, !!defaultRandom, state.plannedDates[tid] || 0
  );
  if (!opt) { setStatus('Nothing was changed.'); return; }
  const payload = { user: u.id, set: g.set, all: false, ids: [tid], sha256: g.sha256, randomizeDates: !!opt.randomize };
  if (opt.randomize) { payload.rangeStart = opt.rangeStart; payload.rangeEnd = opt.rangeEnd; }
  else if (opt.customSec > 0) { payload.customDates = {}; payload.customDates[String(tid)] = opt.customSec; }
  state.busy = true; updateButtons(); setStatus('Unlocking and verifying SHA-256 checksums...');
  try {
    const d = await api('/api/unlock', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify(payload) });
    delete state.plannedDates[tid];
    state.selected.delete(tid);
    await selectUser(u.id);
    await selectGame(g.set);
    setStatus(`Done: "${t.name}" unlocked${opt.randomize || opt.customSec ? ' with randomized/custom date' : ''} (${d.consoleOnly?'console only':'waiting for PSN'}).`, 'ok');
  } catch (e) { setStatus(e.message, 'err'); }
  state.busy = false; updateButtons();
}

async function doUnlock(all) {
  const g = state.game, u = state.user;
  if (!g || !u) return;
  const ids = all ? g.trophies.filter(t => !t.earned).map(t => t.id) : Array.from(state.selected);
  if (ids.length === 0) { setStatus('Select at least one locked trophy first.', 'err'); return; }
  const hasPlat = g.trophies.some(t => t.grade === 1 && !t.earned && ids.includes(t.id));
  if (hasPlat && g.trophies.some(t => t.group === 0 && t.grade !== 1 && !t.earned && !ids.includes(t.id))) {
    setStatus('The platinum needs all the other trophies of the base game first.', 'err'); return;
  }
  const warn = (g.isRunning ? 'GAME APPEARS TO BE RUNNING! Close it first or changes may be overwritten.\n\n' : '') +
    ((state.linked || u.hasPsnTrophies)
      ? 'THIS USER HAS BEEN ON PSN. Trophies are unlocked on this PS5 only and are not queued for PSN. Restore the original before going online.'
      : 'Use a PS5 user without a PSN account. Trophies are marked as waiting for PSN, so going online can lead to a ban. Restore original before going online.');
  const opt = await askUnlockOptions(
    all ? 'Unlock All Trophies' : 'Unlock Selected Trophies',
    `Unlock ${ids.length} troph${ids.length===1?'y':'ies'} in ${g.title} for ${userLabel(u)}?\n\nMake sure the game is completely closed on the PS5.`,
    warn, `Unlock ${ids.length}`, !!g.isRunning, ids.length === 1, false, ids.length === 1 ? (state.plannedDates[ids[0]] || 0) : 0
  );
  if (!opt) { setStatus('Nothing was changed.'); return; }
  const payload = { user: u.id, set: g.set, all: !!all, ids, sha256: g.sha256, randomizeDates: !!opt.randomize };
  if (opt.randomize) { payload.rangeStart = opt.rangeStart; payload.rangeEnd = opt.rangeEnd; }
  else if (ids.length === 1 && opt.customSec > 0) { payload.customDates = {}; payload.customDates[String(ids[0])] = opt.customSec; }
  state.busy = true; updateButtons(); setStatus('Unlocking and verifying SHA-256 checksums...');
  try {
    const d = await api('/api/unlock', {
      method: 'POST', headers: {'Content-Type':'application/json'},
      body: JSON.stringify(payload)
    });
    state.selected.clear();
    await selectUser(u.id);
    await selectGame(g.set);
    setStatus(`Done: ${d.unlocked} troph${d.unlocked===1?'y':'ies'} unlocked${opt.randomize || opt.customSec ? ' with randomized/custom dates' : ''} and verified (${d.consoleOnly?'console only':'waiting for PSN'}). Restart PS5 if the list has not refreshed.`, 'ok');
  } catch (e) { setStatus(e.message, 'err'); }
  state.busy = false; updateButtons();
}

async function doRestore() {
  const g = state.game, u = state.user;
  if (!g || !u) return;
  const ok = await ask('Restore Original Trophy File',
    `Restore the saved original TRPTITLE.DAT of ${g.title} for ${userLabel(u)}?\n\nAnything unlocked after the backup was made will be lost. Close the game first.`,
    'This replaces the current file on the PS5 with the verified original backup.', 'Restore Original', true);
  if (!ok) { setStatus('Nothing was changed.'); return; }
  state.busy = true; updateButtons(); setStatus('Restoring original backup...');
  try {
    await api('/api/restore', {
      method: 'POST', headers: {'Content-Type':'application/json'},
      body: JSON.stringify({ user: u.id, set: g.set })
    });
    await selectUser(u.id);
    await selectGame(g.set);
    setStatus('Original trophy file restored and verified.', 'ok');
  } catch (e) { setStatus(e.message, 'err'); }
  state.busy = false; updateButtons();
}

async function doBackupAll() {
  if (!state.user) return;
  state.busy = true; updateButtons(); setStatus(`Backing up all trophy files for ${userShort(state.user)}...`);
  try {
    const d = await api('/api/backup', {
      method: 'POST', headers: {'Content-Type':'application/json'},
      body: JSON.stringify({ user: state.user.id })
    });
    await selectUser(state.user.id);
    setStatus(`Backed up ${d.count} trophy files to ${d.folder}`, 'ok');
  } catch (e) { setStatus(e.message, 'err'); }
  state.busy = false; updateButtons();
}

/* ==================== Backup Manager Modal (No. 3 Focus) ==================== */

function openBackupModal(tab='game') {
  state.bmTab = tab;
  $('backupModalBg').classList.add('open');
  renderBmTabs();
  loadBmTab();
}
function closeBackupModal() { $('backupModalBg').classList.remove('open'); }
function renderBmTabs() {
  $('bmTabs').querySelectorAll('.tab').forEach(b => b.classList.toggle('active', b.dataset.tab === state.bmTab));
}
async function loadBmTab() {
  const c = $('bmContent');
  c.innerHTML = '<div class="empty">Loading...</div>';
  if (state.bmTab === 'game') await renderBmGame(c);
  else if (state.bmTab === 'all') await renderBmAll(c);
  else if (state.bmTab === 'usb') await renderBmUsb(c);
  else if (state.bmTab === 'transfer') renderBmTransfer(c);
}

function kindBadge(kind) {
  if (kind === 'original') return '<span class="badge b-ok">Original</span>';
  if (kind === 'before') return '<span class="badge b-warn">Before edit</span>';
  if (kind === 'backup') return '<span class="badge b-info">Full backup</span>';
  if (kind === 'imported') return '<span class="badge b-plat">USB import</span>';
  if (kind === 'uploaded') return '<span class="badge b-gold">Uploaded</span>';
  return `<span class="badge b-muted">${esc(kind)}</span>`;
}

async function renderBmGame(c) {
  if (!state.user || !state.game) {
    c.innerHTML = '<div class="empty">Select a game on the main screen first to manage its snapshots.</div>';
    return;
  }
  try {
    const d = await api(`/api/backups?user=${encodeURIComponent(state.user.id)}&set=${encodeURIComponent(state.game.set)}`);
    $('bmUsage').textContent = `${d.snapshotCount} folders · ${fmtBytes(d.totalBytes)}`;
    const list = d.snapshots || [];
    if (list.length === 0) {
      c.innerHTML = `<div class="empty">No snapshots saved yet for <b>${esc(state.game.title)}</b>.<br><br><button class="primary" onclick="doBackupAll().then(()=>loadBmTab())">Back up all trophy files now</button></div>`;
      return;
    }
    c.innerHTML = `<div class="meta" style="margin-bottom:10px">Snapshots for <b>${esc(state.game.title)}</b> (${esc(state.game.set)}) — restoring any snapshot saves a safety copy of your current file first.</div>` +
      list.map(s => `<div class="tbl-row">
        <div class="g-cover" style="width:42px;height:42px"><img src="/api/icon?set=${encodeURIComponent(state.game.set)}&platform=ps5" loading="lazy" alt="" onerror="onIconErr(this,0)"></div>
        <div class="grow">
          <div class="title">${esc(s.title || state.game.title)} ${kindBadge(s.kind)} ${s.understood?'<span class="badge b-ok">SHA OK</span>':'<span class="badge b-danger">Invalid</span>'} ${s.onPsn?'<span class="badge b-warn">PSN</span>':''}</div>
          <div class="game-tag">${esc(state.game.set)}${s.ppsa?' · '+esc(s.ppsa):''} · Folder: ${esc(s.name)}</div>
          <div class="sub">${esc(s.date)} &middot; ${s.earned}/${s.total} trophies &middot; ${fmtBytes(s.size)} &middot; sha256: ${esc((s.sha256||'').slice(0,12))}...</div>
        </div>
        <button class="sm primary" data-act="restore" data-snap="${esc(s.name)}" ${s.understood?'':'disabled'}>Restore</button>
        <a href="/api/download?user=${encodeURIComponent(state.user.id)}&set=${encodeURIComponent(state.game.set)}&snapshot=${encodeURIComponent(s.name)}" download><button class="sm" type="button">Download</button></a>
        ${s.kind==='original'?'':`<button class="sm danger" data-act="del" data-snap="${esc(s.name)}">Delete</button>`}
      </div>`).join('');

    c.querySelectorAll('button[data-act="restore"]').forEach(b => {
      b.onclick = async () => {
        const snap = b.dataset.snap;
        if (!await ask('Restore Snapshot', `Restore snapshot "${snap}" for ${state.game.title}?\n\nA safety copy (before_*) of your current file will be saved first.`, 'Close the game completely before restoring.', 'Restore Snapshot', true)) return;
        try {
          await api('/api/backup/restore', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify({ user: state.user.id, set: state.game.set, snapshot: snap }) });
          await selectUser(state.user.id);
          await selectGame(state.game.set);
          setStatus(`Snapshot "${snap}" restored and verified.`, 'ok');
          loadBmTab();
        } catch (e) { setStatus(e.message, 'err'); alert(e.message); }
      };
    });
    c.querySelectorAll('button[data-act="del"]').forEach(b => {
      b.onclick = async () => {
        const snap = b.dataset.snap;
        if (!await ask('Delete Snapshot Entry', `Remove "${snap}" entry for ${state.game.title}?`, 'This cannot be undone.', 'Delete', true)) return;
        try {
          await api('/api/backup/delete', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify({ snapshot: snap, user: state.user.id, set: state.game.set }) });
          await loadStatus();
          loadBmTab();
        } catch (e) { setStatus(e.message, 'err'); }
      };
    });
  } catch (e) { c.innerHTML = `<div class="empty">${esc(e.message)}</div>`; }
}

async function renderBmAll(c) {
  try {
    const d = await api('/api/backups');
    $('bmUsage').textContent = `${d.snapshotCount} folders · ${d.fileCount} files · ${fmtBytes(d.totalBytes)}`;
    const list = d.snapshots || [];
    let html = `<div class="box"><div class="row-inline">
      <div style="flex:1"><b>Backup root:</b> <span class="meta">${esc(d.backupRoot)}</span><div class="meta">${d.originalCount} protected original files &middot; ${d.fileCount} total TRPTITLE.DAT files &middot; ${fmtBytes(d.totalBytes)}</div></div>
      <button class="primary sm" id="bmVerifyAll">Verify all integrity</button>
      <button class="sm" id="bmNewBackup">New full backup</button>
    </div><div id="bmVerifyOut" style="margin-top:8px"></div></div>`;

    if (list.length === 0) {
      html += '<div class="empty">No backup folders created yet.</div>';
    } else {
      html += list.map(s => `<div class="tbl-row">
        <div class="grow">
          <div class="title">${esc(s.gamesSummary || s.title || s.name)} ${kindBadge(s.kind)} ${s.hasReport?'<span class="badge b-muted">report.txt</span>':''}</div>
          <div class="game-tag">${esc(s.name)}</div>
          <div class="sub">${esc(s.date)} &middot; ${s.fileCount} file${s.fileCount===1?'':'s'} &middot; ${fmtBytes(s.size)}</div>
        </div>
        ${s.hasReport?`<button class="sm" data-act="report" data-snap="${esc(s.name)}">View report</button>`:''}
        <button class="sm" data-act="verify" data-snap="${esc(s.name)}">Verify</button>
        ${s.kind==='original'?'<span class="badge b-ok">Protected</span>':`<button class="sm danger" data-act="delfolder" data-snap="${esc(s.name)}">Delete</button>`}
      </div>`).join('');
    }
    html += `<div id="bmReportBox"></div>`;
    c.innerHTML = html;

    $('bmNewBackup').onclick = async () => { await doBackupAll(); loadBmTab(); };
    const runVerify = async (snap) => {
      const out = $('bmVerifyOut');
      out.innerHTML = '<div class="meta">Checking SHA-256 hashes of all TRPTITLE.DAT files...</div>';
      try {
        const v = await api('/api/backup/verify', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify(snap ? { snapshot: snap } : {}) });
        const cls = v.corruptFiles > 0 ? 'b-danger' : 'b-ok';
        out.innerHTML = `<div style="margin-bottom:6px"><span class="badge ${cls}">${v.validFiles}/${v.totalFiles} valid</span> <span class="badge ${v.corruptFiles?'b-danger':'b-muted'}">${v.corruptFiles} corrupt</span> <span class="meta">${fmtBytes(v.totalBytes)} checked</span></div><pre class="logbox">${esc(v.details)}</pre>`;
      } catch (e) { out.innerHTML = `<span class="badge b-danger">${esc(e.message)}</span>`; }
    };
    $('bmVerifyAll').onclick = () => runVerify(null);
    c.querySelectorAll('button[data-act="verify"]').forEach(b => b.onclick = () => runVerify(b.dataset.snap));
    c.querySelectorAll('button[data-act="report"]').forEach(b => {
      b.onclick = async () => {
        try {
          const r = await api(`/api/backup/report?snapshot=${encodeURIComponent(b.dataset.snap)}`);
          $('bmReportBox').innerHTML = `<div class="box"><h4>Report: ${esc(r.snapshot)}</h4><pre class="logbox">${esc(r.report)}</pre></div>`;
        } catch (e) { setStatus(e.message, 'err'); }
      };
    });
    c.querySelectorAll('button[data-act="delfolder"]').forEach(b => {
      b.onclick = async () => {
        const snap = b.dataset.snap;
        if (!await ask('Delete Backup Folder', `Permanently delete backup folder "${snap}" and all files inside it?`, 'Originals are never deleted. This cannot be undone.', 'Delete Folder', true)) return;
        try {
          await api('/api/backup/delete', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify({ snapshot: snap }) });
          await loadStatus();
          loadBmTab();
        } catch (e) { setStatus(e.message, 'err'); }
      };
    });
  } catch (e) { c.innerHTML = `<div class="empty">${esc(e.message)}</div>`; }
}

async function renderBmUsb(c) {
  try {
    const d = await api('/api/usb');
    const drives = d.drives || [];
    if (drives.length === 0) {
      c.innerHTML = `<div class="empty">No mounted USB drives detected at <code>/mnt/usb0</code>–<code>/mnt/usb7</code>.<br><br>Plug in a FAT32 / exFAT USB drive on the PS5 and click Refresh.<br><br><button class="primary" onclick="loadBmTab()">Refresh USB drives</button></div>`;
      return;
    }
    if (!state.usbSelected || !drives.find(x => x.path === state.usbSelected)) state.usbSelected = drives[0].path;
    const sel = drives.find(x => x.path === state.usbSelected);
    let html = `<div class="box"><div class="row-inline">
      <label class="meta">USB Drive:</label>
      <select id="usbDriveSel">${drives.map(x => `<option value="${esc(x.path)}"${x.path===state.usbSelected?' selected':''}>${esc(x.label)} (${esc(x.path)}) — ${fmtBytes(x.freeBytes)} free</option>`).join('')}</select>
      <button class="sm" id="usbRefresh">Refresh</button>
      <span class="meta">${sel.writable?'Writable':'Read-only'} &middot; ${sel.backupFiles} backup file${sel.backupFiles===1?'':'s'} found</span>
    </div>
    <div class="row-inline" style="margin-top:10px">
      <button class="primary sm" id="usbExportAll" ${sel.writable?'':'disabled'}>Export ALL internal backups to USB</button>
      <button class="ok sm" id="usbExportLive" ${sel.writable && state.user?'':'disabled'}>Back up live user files to USB</button>
      <button class="sm" id="usbImportAll" ${sel.hasBackups?'':'disabled'}>Import ALL backups from USB</button>
    </div>
    <div id="usbStatus" class="meta" style="margin-top:8px"></div></div>`;

    html += `<div id="usbSnaps"><div class="meta">Reading snapshots on ${esc(sel.path)}...</div></div>`;
    c.innerHTML = html;

    $('usbDriveSel').onchange = e => { state.usbSelected = e.target.value; renderBmUsb(c); };
    $('usbRefresh').onclick = () => renderBmUsb(c);
    $('usbExportAll').onclick = async () => {
      $('usbStatus').textContent = 'Exporting all backups to USB (verified byte-for-byte)...';
      try {
        const r = await api('/api/usb/export', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify({ path: sel.path, mode: 'all' }) });
        $('usbStatus').textContent = `Exported ${r.files} files (${fmtBytes(r.bytes)}) to ${r.destination}`;
        setStatus(`Exported ${r.files} backup files to USB.`, 'ok');
        renderBmUsb(c);
      } catch (e) { $('usbStatus').textContent = 'Error: ' + e.message; }
    };
    $('usbExportLive').onclick = async () => {
      $('usbStatus').textContent = 'Backing up live user trophy files to USB...';
      try {
        const r = await api('/api/usb/export', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify({ path: sel.path, mode: 'live', user: state.user.id }) });
        $('usbStatus').textContent = `Saved ${r.files} live files (${fmtBytes(r.bytes)}) to ${r.destination}`;
        setStatus(`Saved ${r.files} live trophy files to USB.`, 'ok');
        renderBmUsb(c);
      } catch (e) { $('usbStatus').textContent = 'Error: ' + e.message; }
    };
    $('usbImportAll').onclick = async () => {
      if (!await ask('Import All From USB', `Import validated backup folders from ${sel.path} to the PS5 internal backup store?`, 'Existing "originals" backups will NOT be overwritten.', 'Import All', false)) return;
      $('usbStatus').textContent = 'Importing and verifying TRPTITLE.DAT files from USB...';
      try {
        const r = await api('/api/usb/import', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify({ path: sel.path }) });
        $('usbStatus').textContent = `Imported ${r.files} files (${fmtBytes(r.bytes)}), skipped ${r.skipped} (existing originals or invalid).`;
        await loadStatus();
        renderBmUsb(c);
      } catch (e) { $('usbStatus').textContent = 'Error: ' + e.message; }
    };

    const sd = await api('/api/usb/snapshots?path=' + encodeURIComponent(sel.path));
    const snaps = sd.snapshots || [];
    $('usbSnaps').innerHTML = snaps.length === 0
      ? '<div class="empty">No <code>ps5_trophy_unlocker_backups</code> snapshots found on this USB drive yet.</div>'
      : snaps.map(s => `<div class="tbl-row">
          <div class="grow">
            <div class="title">${esc(s.name)} ${kindBadge(s.kind)}</div>
            <div class="sub">${esc(s.date)} &middot; ${s.fileCount} files &middot; ${fmtBytes(s.size)}</div>
          </div>
          <button class="sm primary" data-uimp="${esc(s.name)}">Import to PS5</button>
        </div>`).join('');
    $('usbSnaps').querySelectorAll('button[data-uimp]').forEach(b => {
      b.onclick = async () => {
        const snap = b.dataset.uimp;
        try {
          const r = await api('/api/usb/import', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify({ path: sel.path, snapshot: snap }) });
          $('usbStatus').textContent = `Imported "${snap}": ${r.files} files (${fmtBytes(r.bytes)}), skipped ${r.skipped}.`;
          await loadStatus();
        } catch (e) { $('usbStatus').textContent = 'Error: ' + e.message; }
      };
    });
  } catch (e) { c.innerHTML = `<div class="empty">${esc(e.message)}</div>`; }
}

function renderBmTransfer(c) {
  const g = state.game, u = state.user;
  c.innerHTML = `
    <div class="box">
      <h4>Export Full Trophy Report (${u ? esc(userShort(u)) : 'no user'})</h4>
      <div class="row-inline">
        <button class="sm primary" id="trExpJson" ${u?'':'disabled'}>Download JSON report</button>
        <button class="sm primary" id="trExpCsv" ${u?'':'disabled'}>Download CSV report</button>
      </div>
    </div>
    <div class="box">
      <h4>Download TRPTITLE.DAT ${g ? `(${esc(g.title)} · ${esc(g.set)})` : ''}</h4>
      ${g && u ? `<div class="row-inline">
        <a href="/api/download?user=${encodeURIComponent(u.id)}&set=${encodeURIComponent(g.set)}" download><button class="sm primary" type="button">Download live TRPTITLE.DAT</button></a>
        ${g.hasOriginal ? `<a href="/api/download?user=${encodeURIComponent(u.id)}&set=${encodeURIComponent(g.set)}&snapshot=originals" download><button class="sm" type="button">Download original backup</button></a>` : '<span class="meta">No original backup yet</span>'}
      </div>` : '<div class="meta">Select a game first to download or upload its TRPTITLE.DAT.</div>'}
    </div>
    <div class="box">
      <h4>Inspect &amp; Upload TRPTITLE.DAT ${g ? `for ${esc(g.title)}` : ''}</h4>
      <div class="row-inline">
        <input type="file" id="trFileInput" accept=".dat,.DAT,application/octet-stream" ${g?'':'disabled'}>
        <button class="sm" id="trInspectBtn" disabled>Inspect file</button>
      </div>
      <div id="trInspectOut" style="margin-top:10px"></div>
      <div class="row-inline" style="margin-top:10px">
        <button class="sm" id="trSaveSnapBtn" disabled>Save as snapshot only</button>
        <button class="sm danger" id="trRestoreUpBtn" disabled>Restore uploaded file to PS5</button>
      </div>
    </div>
  `;

  $('trExpJson').onclick = () => { if (u) location.href = `/api/export?user=${encodeURIComponent(u.id)}&format=json`; };
  $('trExpCsv').onclick = () => { if (u) location.href = `/api/export?user=${encodeURIComponent(u.id)}&format=csv`; };

  const fi = $('trFileInput');
  const inspectBtn = $('trInspectBtn');
  const saveSnapBtn = $('trSaveSnapBtn');
  const restoreBtn = $('trRestoreUpBtn');
  const out = $('trInspectOut');

  fi.onchange = () => {
    state.uploadFile = fi.files && fi.files[0] ? fi.files[0] : null;
    state.uploadInfo = null;
    inspectBtn.disabled = !state.uploadFile;
    saveSnapBtn.disabled = true;
    restoreBtn.disabled = true;
    out.innerHTML = state.uploadFile ? `<div class="meta">Selected: ${esc(state.uploadFile.name)} (${fmtBytes(state.uploadFile.size)}) — click Inspect file first.</div>` : '';
  };

  inspectBtn.onclick = async () => {
    if (!state.uploadFile) return;
    out.innerHTML = '<div class="meta">Inspecting and verifying SHA-256 block hashes...</div>';
    try {
      const buf = await state.uploadFile.arrayBuffer();
      const d = await api('/api/inspect', { method: 'POST', headers: {'Content-Type':'application/octet-stream'}, body: buf });
      state.uploadInfo = d;
      const curEarned = g ? g.trophies.filter(t => t.earned).length : 0;
      const match = g && d.total === g.trophies.length;
      out.innerHTML = `<div class="tbl-row" style="margin:0"><div class="grow">
        <div class="title">${d.understood?'<span class="badge b-ok">VALID TRPTITLE.DAT</span>':'<span class="badge b-danger">INVALID</span>'} ${d.onPsn?'<span class="badge b-warn">Has PSN trophies</span>':'<span class="badge b-info">No PSN trophies</span>'} ${g && !match ? '<span class="badge b-danger">Trophy count mismatch</span>':''}</div>
        <div class="sub">Earned: ${d.earned}/${d.total} (current on PS5: ${curEarned}/${g?g.trophies.length:'?'}) &middot; ${fmtBytes(d.size)} &middot; Hashes: ${d.hashes?'OK':'FAIL'} &middot; Records: ${d.records?'OK':'FAIL'} &middot; Masks: ${d.masks?'OK':'FAIL'}</div>
        <div class="meta" style="margin-top:4px">${esc(d.report)}</div>
      </div></div>`;
      saveSnapBtn.disabled = !d.understood;
      restoreBtn.disabled = !(d.understood && match);
    } catch (e) { out.innerHTML = `<span class="badge b-danger">${esc(e.message)}</span>`; }
  };

  const doUpload = async (saveOnly) => {
    if (!state.uploadFile || !g || !u) return;
    if (!saveOnly) {
      if (!await ask('Restore Uploaded TRPTITLE.DAT',
        `Replace ${g.title} on PS5 with "${state.uploadFile.name}" (${state.uploadInfo.earned}/${state.uploadInfo.total} trophies)?\n\nYour current file will be backed up to before_* and the uploaded file archived to uploaded_*.`,
        'Make sure the game is completely closed on the PS5.', 'Restore Uploaded File', true)) return;
    }
    try {
      const buf = await state.uploadFile.arrayBuffer();
      const q = `/api/upload?user=${encodeURIComponent(u.id)}&set=${encodeURIComponent(g.set)}&saveOnly=${saveOnly?'1':'0'}&expectedSha256=${encodeURIComponent(g.sha256||'')}`;
      const r = await api(q, { method: 'POST', headers: {'Content-Type':'application/octet-stream'}, body: buf });
      if (saveOnly) {
        out.innerHTML += `<div style="margin-top:6px"><span class="badge b-ok">Saved as snapshot: ${esc(r.snapshot)}</span></div>`;
        setStatus(`Uploaded file saved as snapshot ${r.snapshot}.`, 'ok');
        await loadStatus();
      } else {
        setStatus(`Uploaded TRPTITLE.DAT restored and verified (archived as ${r.snapshot}).`, 'ok');
        closeBackupModal();
        await selectUser(u.id);
        await selectGame(g.set);
      }
    } catch (e) { out.innerHTML += `<div style="margin-top:6px"><span class="badge b-danger">${esc(e.message)}</span></div>`; }
  };
  saveSnapBtn.onclick = () => doUpload(true);
  restoreBtn.onclick = () => doUpload(false);
}

/* ==================== Diagnostics / Logs Modal (No. 4) ==================== */

async function openDiagModal() {
  $('diagModalBg').classList.add('open');
  await refreshDiag();
}
function closeDiagModal() { $('diagModalBg').classList.remove('open'); }
async function refreshDiag() {
  const c = $('diagContent');
  c.innerHTML = '<div class="empty">Loading diagnostics...</div>';
  try {
    const d = await api('/api/logs');
    state.lastLogs = d.logs || '';
    const badGames = state.games.filter(g => !g.understood);
    let html = `<div class="box"><h4>Active Process Detection</h4>
      <div class="meta">${d.anyGameRunning ? `Detected: <b>${esc(d.runningPpsa || 'eboot.bin')}</b> (${esc(d.runningApp || '')})` : 'No running PS5 game (PPSA / eboot.bin) detected.'}</div>
    </div>`;
    html += `<div class="box"><h4>TRPTITLE.DAT Parse Reports (${state.games.length} games, ${badGames.length} different)</h4>
      <div style="max-height:200px;overflow-y:auto">` +
      (state.games.length === 0 ? '<div class="meta">No games loaded.</div>' :
        state.games.map(g => `<div style="padding:5px 0;border-bottom:1px solid rgba(36,76,135,.35);font-size:12px">
          <b>${esc(g.title)}</b> <span class="meta">${esc(g.set)} ${esc(g.ppsa||'')}</span> ${g.understood?'<span class="badge b-ok">OK</span>':'<span class="badge b-warn">Different</span>'}
          <div class="meta" style="font-family:ui-monospace,Consolas,monospace">${esc(g.report || g.problem || '')}</div>
        </div>`).join('')) +
      `</div></div>`;
    html += `<div class="box"><h4>Runtime Payload Log</h4><pre class="logbox">${esc(state.lastLogs || '(empty)')}</pre></div>`;
    c.innerHTML = html;
  } catch (e) { c.innerHTML = `<div class="empty">${esc(e.message)}</div>`; }
}

/* ==================== Event Wiring ==================== */

$('userSel').onchange = e => selectUser(e.target.value);
$('gameSearch').oninput = () => renderGames();
$('gameSort').onchange = e => { state.gameSort = e.target.value; renderGames(); };
$('gameFilterBar').querySelectorAll('.pill').forEach(p => {
  p.onclick = () => {
    $('gameFilterBar').querySelectorAll('.pill').forEach(x => x.classList.remove('active'));
    p.classList.add('active'); state.gameFilter = p.dataset.gf; renderGames();
  };
});
$('filterBar').querySelectorAll('.pill[data-f]').forEach(p => {
  p.onclick = () => {
    $('filterBar').querySelectorAll('.pill[data-f]').forEach(x => x.classList.remove('active'));
    p.classList.add('active'); state.filter = p.dataset.f; renderTrophies();
  };
});
$('filterBar').querySelectorAll('.pill[data-gr]').forEach(p => {
  p.onclick = () => {
    $('filterBar').querySelectorAll('.pill[data-gr]').forEach(x => x.classList.remove('active'));
    p.classList.add('active'); state.gradeFilter = Number(p.dataset.gr); renderTrophies();
  };
});
$('groupSel').onchange = e => { state.groupFilter = Number(e.target.value); renderTrophies(); };
$('langSel').onchange = e => {
  state.lang = e.target.value;
  localStorage.setItem('ps5tu_lang', state.lang);
  if (state.game) selectGame(state.game.set, state.lang);
};
$('chkShowHidden').checked = state.showHidden;
$('chkShowHidden').onchange = e => {
  state.showHidden = !!e.target.checked;
  localStorage.setItem('ps5tu_hidden', state.showHidden ? '1' : '0');
  renderTrophies();
};
$('btnSelLocked').onclick = () => {
  if (!state.game) return;
  state.game.trophies.filter(t => !t.earned).forEach(t => state.selected.add(t.id));
  renderTrophies();
};
$('btnClearSel').onclick = () => { state.selected.clear(); renderTrophies(); };
$('btnUnlockSel').onclick = () => doUnlock(false);
$('btnUnlockAll').onclick = () => doUnlock(true);
$('btnRestore').onclick = () => doRestore();
$('btnBackupAll').onclick = () => doBackupAll();
$('btnBackups').onclick = () => openBackupModal(state.game ? 'game' : 'all');
$('btnGameSnaps').onclick = () => openBackupModal('game');
$('btnGameDownload').onclick = () => {
  if (state.user && state.game) location.href = `/api/download?user=${encodeURIComponent(state.user.id)}&set=${encodeURIComponent(state.game.set)}`;
};
$('btnGameUpload').onclick = () => openBackupModal('transfer');
$('btnExportJson').onclick = () => { if (state.user) location.href = `/api/export?user=${encodeURIComponent(state.user.id)}&format=json`; };
$('btnExportCsv').onclick = () => { if (state.user) location.href = `/api/export?user=${encodeURIComponent(state.user.id)}&format=csv`; };
$('bmClose').onclick = closeBackupModal;
$('bmTabs').querySelectorAll('.tab').forEach(b => {
  b.onclick = () => { state.bmTab = b.dataset.tab; renderBmTabs(); loadBmTab(); };
});
$('btnDiag').onclick = openDiagModal;
$('diagClose').onclick = closeDiagModal;
$('diagRefresh').onclick = refreshDiag;
$('diagCopy').onclick = () => {
  if (navigator.clipboard && state.lastLogs) navigator.clipboard.writeText(state.lastLogs).then(() => setStatus('Logs copied to clipboard.', 'ok'));
};
$('btnRefresh').onclick = () => { loadStatus(); loadUsers(state.user && state.user.id); };
$('btnStop').onclick = async () => {
  if (!await ask('Stop TrophyVault', 'Shut down the TrophyVault payload server?', '', 'Stop Payload', true)) return;
  try { await api('/api/shutdown', { method: 'POST' }); } catch {}
  setStatus('Payload stopped. You can close this tab.', 'ok');
  document.querySelectorAll('button,select,input').forEach(el => el.disabled = true);
};

/* ==================== PS5 Controller / Gamepad + Keyboard Nav (No. 4) ==================== */
let gpPane = 0; // 0 = games, 1 = trophies
let gpIdx = 0;
let gpEl = null;
const gpPrev = {};

function clearGpFocus() {
  if (gpEl) { gpEl.classList.remove('gp-focus'); gpEl = null; }
}
function getGpItems() {
  if ($('modalBg').classList.contains('open')) return Array.from($('modalBg').querySelectorAll('button:not(:disabled)'));
  if ($('backupModalBg').classList.contains('open')) return Array.from($('backupModalBg').querySelectorAll('button:not(:disabled),select:not(:disabled),input:not(:disabled)'));
  if ($('diagModalBg').classList.contains('open')) return Array.from($('diagModalBg').querySelectorAll('button:not(:disabled)'));
  if (gpPane === 0) return Array.from($('gamesList').querySelectorAll('.game-item'));
  return Array.from($('trophyList').querySelectorAll('.trop-row input[type=checkbox]:not(.unlocked-cb):not(:disabled)'));
}
function moveGp(delta) {
  const items = getGpItems();
  if (items.length === 0) { clearGpFocus(); return; }
  gpIdx = (gpIdx + delta + items.length) % items.length;
  clearGpFocus();
  const target = items[gpIdx];
  gpEl = target.type === 'checkbox' ? target.closest('.trop-row') || target : target;
  gpEl.classList.add('gp-focus');
  gpEl.scrollIntoView({ block: 'nearest' });
}
function actGp() {
  const items = getGpItems();
  if (items.length === 0) return;
  const target = items[Math.min(gpIdx, items.length - 1)];
  if (!target) return;
  if (target.type === 'checkbox') { target.checked = !target.checked; target.onchange && target.onchange(); }
  else target.click();
}
function gpPressed(gp, idx) {
  const now = !!(gp.buttons[idx] && gp.buttons[idx].pressed);
  const was = !!gpPrev[idx];
  gpPrev[idx] = now;
  return now && !was;
}
function pollGamepad() {
  const pads = navigator.getGamepads ? navigator.getGamepads() : [];
  const gp = Array.from(pads).find(Boolean);
  if (gp) {
    $('gpHint').classList.add('on');
    const ay = gp.axes[1] || 0;
    const up = gpPressed(gp, 12) || (ay < -0.65 && !gpPrev.ay);
    const dn = gpPressed(gp, 13) || (ay > 0.65 && !gpPrev.ay);
    gpPrev.ay = Math.abs(ay) > 0.5;
    if (up) moveGp(-1);
    if (dn) moveGp(1);
    if (gpPressed(gp, 4) || gpPressed(gp, 5)) { // L1 / R1
      if ($('backupModalBg').classList.contains('open')) {
        const tabs = ['game','all','usb','transfer'];
        const i = tabs.indexOf(state.bmTab);
        state.bmTab = tabs[(i + (gpPrev[5]?1:tabs.length-1)) % tabs.length];
        renderBmTabs(); loadBmTab(); gpIdx = 0;
      } else {
        gpPane = gpPane === 0 ? 1 : 0; gpIdx = 0; moveGp(0);
      }
    }
    if (gpPressed(gp, 0)) actGp(); // Cross
    if (gpPressed(gp, 1)) { // Circle
      if ($('modalBg').classList.contains('open')) $('modalCancel').click();
      else if ($('backupModalBg').classList.contains('open')) closeBackupModal();
      else if ($('diagModalBg').classList.contains('open')) closeDiagModal();
      clearGpFocus();
    }
    if (gpPressed(gp, 3)) openBackupModal(state.game ? 'game' : 'all'); // Triangle
    if (gpPressed(gp, 2)) openDiagModal(); // Square
  }
  requestAnimationFrame(pollGamepad);
}
requestAnimationFrame(pollGamepad);

document.addEventListener('keydown', e => {
  if (e.key === 'Escape') {
    if ($('modalBg').classList.contains('open')) $('modalCancel').click();
    else if ($('backupModalBg').classList.contains('open')) closeBackupModal();
    else if ($('diagModalBg').classList.contains('open')) closeDiagModal();
    clearGpFocus();
  }
});

loadStatus(); loadUsers();
</script>
</body>
</html>
'''

out = pathlib.Path(__file__).resolve().parent / "web_ui.h"
lines = ["#ifndef WEB_UI_H", "#define WEB_UI_H", "", "static const char WEB_UI_HTML[] ="]
for line in HTML.splitlines():
    esc = line.replace("\\", "\\\\").replace('"', '\\"')
    lines.append(f'"{esc}\\n"')
lines[-1] += ";"
lines.append("")
lines.append("#endif")
out.write_text("\n".join(lines) + "\n", encoding="utf-8")
print(f"Wrote {out} ({out.stat().st_size} bytes, {len(HTML.splitlines())} HTML lines)")
