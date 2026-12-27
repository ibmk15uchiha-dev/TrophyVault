// PS5 Trophy Unlocker. SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace PS5Trophies
{
    static class UiTheme
    {
        public static readonly Color Back = Color.FromArgb(11, 15, 25);       // Deep obsidian canvas
        public static readonly Color Dark = Color.FromArgb(15, 22, 36);       // Elevated slate surface
        public static readonly Color Panel = Color.FromArgb(17, 25, 44);      // Card panel
        public static readonly Color Inset = Color.FromArgb(9, 13, 22);       // Inset dark field
        public static readonly Color Line = Color.FromArgb(36, 50, 77);       // Crisp subtle hairline
        public static readonly Color Accent = Color.FromArgb(56, 189, 248);   // Electric PlayStation cyan
        public static readonly Color AccentFill = Color.FromArgb(2, 132, 199);// Primary action fill
        public static readonly Color Indigo = Color.FromArgb(79, 70, 229);    // Secondary accent
        public static readonly Color Muted = Color.FromArgb(148, 163, 184);   // Slate muted text

        [DllImport("dwmapi.dll")]
        static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);

        public static void ApplyDarkTitleBar(Form form)
        {
            try
            {
                int useDark = 1;
                DwmSetWindowAttribute(form.Handle, 20, ref useDark, sizeof(int));
            }
            catch { }
        }

        public static void Style(Button b, string text, bool primary = false)
        {
            b.Text = text;
            b.FlatStyle = FlatStyle.Flat;
            b.BackColor = primary ? AccentFill : Panel;
            b.ForeColor = Color.White;
            b.FlatAppearance.BorderColor = primary ? Accent : Line;
            b.FlatAppearance.MouseOverBackColor = primary ? Color.FromArgb(14, 165, 233) : Color.FromArgb(30, 44, 72);
            b.Cursor = Cursors.Hand;
        }

        public static void SetupList(ListView l, bool multi, params object[] columns)
        {
            l.View = View.Details;
            l.FullRowSelect = true;
            l.MultiSelect = multi;
            l.HideSelection = false;
            l.ShowItemToolTips = true;
            l.BackColor = Inset;
            l.ForeColor = Color.FromArgb(241, 245, 249);
            l.BorderStyle = BorderStyle.FixedSingle;
            for (int i = 0; i < columns.Length; i += 2)
                l.Columns.Add((string)columns[i], (int)columns[i + 1]);
        }
    }

    public sealed class BackupManagerForm : Form
    {
        readonly string backupsRoot, user, reportText;
        readonly List<Game> allGames;
        readonly Game currentGame;
        readonly Func<byte[], Task> onRestoreBytes;
        readonly Action<string> onStatus;

        readonly TabControl tabs = new TabControl();
        readonly Label usageLabel = new Label();
        readonly ListView gameSnaps = new ListView(), allSnaps = new ListView();
        readonly TextBox verifyOut = new TextBox(), inspectOut = new TextBox(), usbOut = new TextBox();
        readonly ComboBox usbDriveSel = new ComboBox();
        readonly Button btnRestoreSnap = new BlueButton(), btnSaveSnapCopy = new BlueButton(), btnDelSnap = new BlueButton();
        readonly Button btnViewReport = new BlueButton(), btnVerifyOne = new BlueButton(), btnDelFolder = new BlueButton();
        readonly Button btnSaveUploadedSnap = new BlueButton(), btnRestoreUploaded = new BlueButton();
        byte[] uploadedBytes;
        string uploadedName;
        TrophyFile uploadedParsed;

        public bool ChangedConsole { get; private set; }

        public BackupManagerForm(string backupsRoot, string user, List<Game> allGames, Game currentGame,
                                 string reportText, Func<byte[], Task> onRestoreBytes, Action<string> onStatus, int startTab = 0)
        {
            this.backupsRoot = backupsRoot;
            this.user = user;
            this.allGames = allGames ?? new List<Game>();
            this.currentGame = currentGame;
            this.reportText = reportText ?? "";
            this.onRestoreBytes = onRestoreBytes;
            this.onStatus = onStatus;

            Text = "TrophyVault — Backup Manager, USB & Transfer";
            Font = new Font("Segoe UI", 9.5f);
            ClientSize = new Size(920, 580);
            MinimumSize = new Size(760, 480);
            StartPosition = FormStartPosition.CenterParent;
            BackColor = UiTheme.Back;
            ForeColor = Color.White;
            KeyPreview = true;
            HandleCreated += (s, e) => UiTheme.ApplyDarkTitleBar(this);
            KeyDown += (s, e) => { if (e.KeyCode == Keys.Escape) Close(); };

            usageLabel.SetBounds(14, 10, 832, 22);
            usageLabel.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            usageLabel.ForeColor = UiTheme.Muted;

            tabs.SetBounds(12, 36, 836, 474);
            tabs.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;

            tabs.TabPages.Add(BuildGameTab());
            tabs.TabPages.Add(BuildAllTab());
            tabs.TabPages.Add(BuildUsbTab());
            tabs.TabPages.Add(BuildTransferTab());

            var closeBtn = new BlueButton();
            UiTheme.Style(closeBtn, "Close");
            closeBtn.SetBounds(748, 518, 100, 30);
            closeBtn.Anchor = AnchorStyles.Bottom | AnchorStyles.Right;
            closeBtn.Click += (s, e) => Close();

            var openRootBtn = new BlueButton();
            UiTheme.Style(openRootBtn, "Open backups folder");
            openRootBtn.SetBounds(12, 518, 175, 30);
            openRootBtn.Anchor = AnchorStyles.Bottom | AnchorStyles.Left;
            openRootBtn.Click += (s, e) =>
            {
                Directory.CreateDirectory(backupsRoot);
                Process.Start("explorer.exe", "\"" + backupsRoot + "\"");
            };

            Controls.AddRange(new Control[] { usageLabel, tabs, openRootBtn, closeBtn });
            if (startTab >= 0 && startTab < tabs.TabPages.Count) tabs.SelectedIndex = startTab;
            RefreshAll();
        }

        TabPage BuildGameTab()
        {
            var page = new TabPage("This Game") { BackColor = UiTheme.Panel, ForeColor = Color.White };
            var lbl = new Label { Location = new Point(12, 10), Size = new Size(790, 22), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            lbl.Text = currentGame != null
                ? "Snapshots for " + currentGame.Title + " (" + currentGame.Set + ") — restoring saves a before-* safety copy first."
                : "Select a game on the main screen first to manage its snapshots.";

            UiTheme.SetupList(gameSnaps, false, "Game", 200, "Snapshot Folder", 220, "Kind", 78, "Date", 135, "Trophies", 72, "Check", 68, "PSN", 46, "Size", 68);
            gameSnaps.SetBounds(12, 36, 860, 365);
            gameSnaps.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            gameSnaps.SelectedIndexChanged += (s, e) => UpdateGameSnapButtons();

            UiTheme.Style(btnRestoreSnap, "Restore selected"); btnRestoreSnap.SetBounds(12, 400, 150, 32);
            UiTheme.Style(btnSaveSnapCopy, "Save copy as..."); btnSaveSnapCopy.SetBounds(170, 400, 140, 32);
            UiTheme.Style(btnDelSnap, "Delete snapshot"); btnDelSnap.SetBounds(318, 400, 140, 32);
            foreach (Button b in new[] { btnRestoreSnap, btnSaveSnapCopy, btnDelSnap }) { b.Anchor = AnchorStyles.Bottom | AnchorStyles.Left; b.Enabled = false; }

            btnRestoreSnap.Click += async (s, e) => await RestoreSelectedGameSnapshot();
            btnSaveSnapCopy.Click += (s, e) => SaveSelectedGameSnapshotCopy();
            btnDelSnap.Click += (s, e) => DeleteSelectedGameSnapshot();

            page.Controls.AddRange(new Control[] { lbl, gameSnaps, btnRestoreSnap, btnSaveSnapCopy, btnDelSnap });
            return page;
        }

        TabPage BuildAllTab()
        {
            var page = new TabPage("All Backups") { BackColor = UiTheme.Panel, ForeColor = Color.White };
            UiTheme.SetupList(allSnaps, false, "Games Included", 290, "Snapshot Folder", 240, "Kind", 80, "Date", 135, "Files", 55, "Size", 75, "Report", 60);
            allSnaps.SetBounds(12, 12, 860, 240);
            allSnaps.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            allSnaps.SelectedIndexChanged += (s, e) => UpdateAllSnapButtons();

            var btnVerifyAll = new BlueButton();
            UiTheme.Style(btnVerifyAll, "Verify all integrity"); btnVerifyAll.SetBounds(12, 255, 165, 30);
            UiTheme.Style(btnVerifyOne, "Verify selected"); btnVerifyOne.SetBounds(185, 255, 130, 30);
            UiTheme.Style(btnViewReport, "View report.txt"); btnViewReport.SetBounds(323, 255, 130, 30);
            UiTheme.Style(btnDelFolder, "Delete folder"); btnDelFolder.SetBounds(461, 255, 125, 30);
            btnVerifyOne.Enabled = btnViewReport.Enabled = btnDelFolder.Enabled = false;

            verifyOut.SetBounds(12, 294, 800, 140);
            verifyOut.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            verifyOut.Multiline = true; verifyOut.ReadOnly = true; verifyOut.ScrollBars = ScrollBars.Vertical;
            verifyOut.BackColor = Color.FromArgb(6, 18, 36); verifyOut.ForeColor = Color.Gainsboro;
            verifyOut.Font = new Font("Consolas", 9f);

            btnVerifyAll.Click += (s, e) => RunVerify(null);
            btnVerifyOne.Click += (s, e) =>
            {
                if (allSnaps.SelectedItems.Count == 1) RunVerify(((BackupSnapshot)allSnaps.SelectedItems[0].Tag).Name);
            };
            btnViewReport.Click += (s, e) =>
            {
                if (allSnaps.SelectedItems.Count != 1) return;
                BackupSnapshot sn = (BackupSnapshot)allSnaps.SelectedItems[0].Tag;
                string rp = Path.Combine(sn.FullPath, "report.txt");
                verifyOut.Text = File.Exists(rp) ? File.ReadAllText(rp) : "No report.txt in this snapshot.";
            };
            btnDelFolder.Click += (s, e) =>
            {
                if (allSnaps.SelectedItems.Count != 1) return;
                BackupSnapshot sn = (BackupSnapshot)allSnaps.SelectedItems[0].Tag;
                if (MessageBox.Show(this, "Permanently delete backup folder '" + sn.Name + "'?\n\nOriginals are never deleted.", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
                try { BackupManager.DeleteSnapshot(backupsRoot, sn.Name); RefreshAll(); }
                catch (Exception ex) { MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error); }
            };

            page.Controls.AddRange(new Control[] { allSnaps, btnVerifyAll, btnVerifyOne, btnViewReport, btnDelFolder, verifyOut });
            return page;
        }

        TabPage BuildUsbTab()
        {
            var page = new TabPage("USB / Folder") { BackColor = UiTheme.Panel, ForeColor = Color.White };
            var lbl = new Label { Text = "Removable drive or target folder:", Location = new Point(12, 16), AutoSize = true };
            usbDriveSel.SetBounds(215, 12, 340, 26); usbDriveSel.DropDownStyle = ComboBoxStyle.DropDown;
            var btnRefreshUsb = new BlueButton(); UiTheme.Style(btnRefreshUsb, "Refresh USB"); btnRefreshUsb.SetBounds(563, 10, 115, 30);
            var btnBrowse = new BlueButton(); UiTheme.Style(btnBrowse, "Browse..."); btnBrowse.SetBounds(686, 10, 115, 30);

            var btnExpAll = new BlueButton(); UiTheme.Style(btnExpAll, "Export ALL internal backups to USB/Folder"); btnExpAll.SetBounds(12, 54, 290, 34);
            var btnExpLive = new BlueButton(); UiTheme.Style(btnExpLive, "Back up live user files to USB/Folder"); btnExpLive.SetBounds(310, 54, 260, 34);
            var btnImpAll = new BlueButton(); UiTheme.Style(btnImpAll, "Import validated backups from USB/Folder"); btnImpAll.SetBounds(578, 54, 234, 34);
            btnExpLive.Enabled = allGames.Exists(g => g.Data != null);

            usbOut.SetBounds(12, 100, 800, 330);
            usbOut.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            usbOut.Multiline = true; usbOut.ReadOnly = true; usbOut.ScrollBars = ScrollBars.Vertical;
            usbOut.BackColor = Color.FromArgb(6, 18, 36); usbOut.ForeColor = Color.Gainsboro;
            usbOut.Font = new Font("Consolas", 9f);

            btnRefreshUsb.Click += (s, e) => PopulateDrives();
            btnBrowse.Click += (s, e) =>
            {
                using (var dlg = new FolderBrowserDialog())
                {
                    dlg.Description = "Choose a USB drive or folder for PS5 trophy backups";
                    if (dlg.ShowDialog(this) == DialogResult.OK) usbDriveSel.Text = dlg.SelectedPath;
                }
            };
            btnExpAll.Click += (s, e) =>
            {
                string dest = usbDriveSel.Text.Trim();
                if (string.IsNullOrEmpty(dest)) { usbOut.Text = "Select or browse to a USB drive/folder first."; return; }
                try
                {
                    long bytes;
                    int n = BackupManager.ExportAllBackups(backupsRoot, dest, out bytes);
                    usbOut.Text = "Exported " + n + " TRPTITLE.DAT files (" + BackupManager.FormatBytes(bytes) + ") to:\r\n" + Path.Combine(dest, "ps5_trophy_unlocker_backups");
                    if (onStatus != null) onStatus("Exported " + n + " backup files.");
                }
                catch (Exception ex) { usbOut.Text = "Export error: " + ex.Message; }
            };
            btnExpLive.Click += (s, e) =>
            {
                string dest = usbDriveSel.Text.Trim();
                if (string.IsNullOrEmpty(dest)) { usbOut.Text = "Select or browse to a USB drive/folder first."; return; }
                try
                {
                    long bytes; string folder;
                    int n = BackupManager.ExportLiveGames(dest, allGames, reportText, out bytes, out folder);
                    usbOut.Text = "Backed up " + n + " live trophy files (" + BackupManager.FormatBytes(bytes) + ") to:\r\n" + folder;
                    if (onStatus != null) onStatus("Backed up " + n + " live files to USB/folder.");
                }
                catch (Exception ex) { usbOut.Text = "Backup error: " + ex.Message; }
            };
            btnImpAll.Click += (s, e) =>
            {
                string src = usbDriveSel.Text.Trim();
                if (string.IsNullOrEmpty(src)) { usbOut.Text = "Select or browse to a USB drive/folder first."; return; }
                if (MessageBox.Show(this, "Import validated backup folders from:\n" + src + "\n\nExisting 'originals' backups will NOT be overwritten.", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
                try
                {
                    int skipped; long bytes;
                    int n = BackupManager.ImportBackupsFrom(src, backupsRoot, out skipped, out bytes);
                    usbOut.Text = "Imported " + n + " valid TRPTITLE.DAT files (" + BackupManager.FormatBytes(bytes) + ").\r\nSkipped (existing originals or invalid): " + skipped;
                    RefreshAll();
                }
                catch (Exception ex) { usbOut.Text = "Import error: " + ex.Message; }
            };

            PopulateDrives();
            page.Controls.AddRange(new Control[] { lbl, usbDriveSel, btnRefreshUsb, btnBrowse, btnExpAll, btnExpLive, btnImpAll, usbOut });
            return page;
        }

        TabPage BuildTransferTab()
        {
            var page = new TabPage("Import / Export") { BackColor = UiTheme.Panel, ForeColor = Color.White };

            var grpExp = new GroupBox { Text = "Export User Trophy Report", ForeColor = Color.White, Bounds = new Rectangle(12, 12, 800, 74), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            var btnJson = new BlueButton(); UiTheme.Style(btnJson, "Export JSON report..."); btnJson.SetBounds(14, 28, 190, 32);
            var btnCsv = new BlueButton(); UiTheme.Style(btnCsv, "Export CSV report..."); btnCsv.SetBounds(214, 28, 190, 32);
            btnJson.Enabled = btnCsv.Enabled = allGames.Count > 0;
            btnJson.Click += (s, e) => ExportReport(false);
            btnCsv.Click += (s, e) => ExportReport(true);
            grpExp.Controls.AddRange(new Control[] { btnJson, btnCsv });

            var grpDl = new GroupBox { Text = "Download Selected Game File", ForeColor = Color.White, Bounds = new Rectangle(12, 98, 800, 74), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            var btnDlLive = new BlueButton(); UiTheme.Style(btnDlLive, "Save live TRPTITLE.DAT..."); btnDlLive.SetBounds(14, 28, 220, 32);
            var btnDlOrig = new BlueButton(); UiTheme.Style(btnDlOrig, "Save original backup..."); btnDlOrig.SetBounds(244, 28, 210, 32);
            btnDlLive.Enabled = currentGame != null && currentGame.Data != null;
            btnDlOrig.Enabled = currentGame != null && File.Exists(Ps5.OriginalOf(currentGame, backupsRoot));
            btnDlLive.Click += (s, e) => SaveBytesDialog(currentGame.Set + "_TRPTITLE.DAT", currentGame.Data);
            btnDlOrig.Click += (s, e) => SaveBytesDialog(currentGame.Set + "_originals_TRPTITLE.DAT", File.ReadAllBytes(Ps5.OriginalOf(currentGame, backupsRoot)));
            grpDl.Controls.AddRange(new Control[] { btnDlLive, btnDlOrig });

            var grpUp = new GroupBox { Text = "Inspect & Upload TRPTITLE.DAT" + (currentGame != null ? " (" + currentGame.Title + ")" : ""), ForeColor = Color.White, Bounds = new Rectangle(12, 184, 800, 246), Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right };
            var btnPick = new BlueButton(); UiTheme.Style(btnPick, "Choose & inspect .DAT file..."); btnPick.SetBounds(14, 28, 220, 32);
            UiTheme.Style(btnSaveUploadedSnap, "Save as snapshot only"); btnSaveUploadedSnap.SetBounds(244, 28, 190, 32);
            UiTheme.Style(btnRestoreUploaded, "Restore file to PS5"); btnRestoreUploaded.SetBounds(444, 28, 180, 32);
            btnPick.Enabled = currentGame != null;
            btnSaveUploadedSnap.Enabled = btnRestoreUploaded.Enabled = false;

            inspectOut.SetBounds(14, 70, 772, 160);
            inspectOut.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            inspectOut.Multiline = true; inspectOut.ReadOnly = true; inspectOut.ScrollBars = ScrollBars.Vertical;
            inspectOut.BackColor = Color.FromArgb(6, 18, 36); inspectOut.ForeColor = Color.Gainsboro;
            inspectOut.Font = new Font("Consolas", 9f);

            btnPick.Click += (s, e) => PickAndInspectFile();
            btnSaveUploadedSnap.Click += (s, e) =>
            {
                if (uploadedBytes == null || currentGame == null) return;
                try
                {
                    string snap = BackupManager.SaveUploadedSnapshot(backupsRoot, currentGame.User, currentGame.Set, uploadedBytes, currentGame.Title, currentGame.Ppsa);
                    inspectOut.AppendText("\r\nSaved as snapshot: " + snap + "\r\n");
                    RefreshAll();
                }
                catch (Exception ex) { MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error); }
            };
            btnRestoreUploaded.Click += async (s, e) =>
            {
                if (uploadedBytes == null || currentGame == null || onRestoreBytes == null) return;
                int earned = uploadedParsed.Trophies.FindAll(t => t.Earned).Count;
                if (MessageBox.Show(this, "Replace " + currentGame.Title + " on the PS5 with '" + uploadedName + "' (" + earned + "/" + uploadedParsed.Trophies.Count + " trophies)?\n\nA before-* backup of the current file will be saved first. Close the game completely.", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
                try
                {
                    BackupManager.SaveUploadedSnapshot(backupsRoot, currentGame.User, currentGame.Set, uploadedBytes, currentGame.Title, currentGame.Ppsa);
                    await onRestoreBytes(uploadedBytes);
                    ChangedConsole = true;
                    inspectOut.AppendText("\r\nRestored and verified on PS5.\r\n");
                    RefreshAll();
                }
                catch (Exception ex) { MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error); }
            };

            grpUp.Controls.AddRange(new Control[] { btnPick, btnSaveUploadedSnap, btnRestoreUploaded, inspectOut });
            page.Controls.AddRange(new Control[] { grpExp, grpDl, grpUp });
            return page;
        }

        void PopulateDrives()
        {
            string prev = usbDriveSel.Text;
            usbDriveSel.Items.Clear();
            foreach (DriveInfo d in DriveInfo.GetDrives())
            {
                try
                {
                    if (d.IsReady && (d.DriveType == DriveType.Removable || d.DriveType == DriveType.Fixed))
                        usbDriveSel.Items.Add(d.RootDirectory.FullName);
                }
                catch { }
            }
            if (!string.IsNullOrEmpty(prev)) usbDriveSel.Text = prev;
            else if (usbDriveSel.Items.Count > 0) usbDriveSel.SelectedIndex = 0;
        }

        void RefreshAll()
        {
            BackupStatsInfo st = BackupManager.Stats(backupsRoot);
            usageLabel.Text = "Backups: " + backupsRoot + "   |   " + st.SnapshotCount + " folders, " + st.FileCount + " files (" + st.OriginalCount + " protected originals), " + BackupManager.FormatBytes(st.TotalBytes);

            var known = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (Game g in allGames) if (!string.IsNullOrEmpty(g.Set) && !string.IsNullOrEmpty(g.Title)) known[g.Set] = g.Title;

            gameSnaps.BeginUpdate();
            gameSnaps.Items.Clear();
            if (currentGame != null)
            {
                foreach (BackupSnapshot sn in BackupManager.ListGameSnapshots(backupsRoot, currentGame.User, currentGame.Set, known))
                {
                    var item = new ListViewItem(new[] {
                        sn.Title ?? currentGame.Title, sn.Name, sn.Kind, sn.Date, sn.Earned + "/" + sn.Total,
                        sn.Understood ? "SHA OK" : "Invalid", sn.OnPsn ? "Yes" : "No",
                        BackupManager.FormatBytes(sn.Size)
                    }) { Tag = sn, ToolTipText = (sn.Title ?? currentGame.Title) + "\nFolder: " + sn.Name + "\nSHA-256: " + sn.Sha256, ForeColor = !sn.Understood ? Color.FromArgb(251, 113, 133) : sn.Kind == "original" ? Color.FromArgb(52, 211, 153) : Color.White };
                    gameSnaps.Items.Add(item);
                }
            }
            gameSnaps.EndUpdate();

            allSnaps.BeginUpdate();
            allSnaps.Items.Clear();
            foreach (BackupSnapshot sn in BackupManager.ListAllSnapshots(backupsRoot, known))
            {
                var item = new ListViewItem(new[] {
                    sn.GamesSummary ?? "-", sn.Name, sn.Kind, sn.Date, sn.FileCount.ToString(),
                    BackupManager.FormatBytes(sn.Size), sn.HasReport ? "Yes" : "-"
                }) { Tag = sn, ToolTipText = (sn.GamesSummary ?? "") + "\nFolder: " + sn.Name, ForeColor = sn.Kind == "original" ? Color.FromArgb(52, 211, 153) : Color.White };
                allSnaps.Items.Add(item);
            }
            allSnaps.EndUpdate();

            UpdateGameSnapButtons();
            UpdateAllSnapButtons();
        }

        void UpdateGameSnapButtons()
        {
            BackupSnapshot sn = gameSnaps.SelectedItems.Count == 1 ? (BackupSnapshot)gameSnaps.SelectedItems[0].Tag : null;
            btnRestoreSnap.Enabled = sn != null && sn.Understood && onRestoreBytes != null;
            btnSaveSnapCopy.Enabled = sn != null;
            btnDelSnap.Enabled = sn != null && sn.Kind != "original";
        }

        void UpdateAllSnapButtons()
        {
            BackupSnapshot sn = allSnaps.SelectedItems.Count == 1 ? (BackupSnapshot)allSnaps.SelectedItems[0].Tag : null;
            btnVerifyOne.Enabled = sn != null;
            btnViewReport.Enabled = sn != null && sn.HasReport;
            btnDelFolder.Enabled = sn != null && sn.Kind != "original";
        }

        async Task RestoreSelectedGameSnapshot()
        {
            if (gameSnaps.SelectedItems.Count != 1 || currentGame == null || onRestoreBytes == null) return;
            BackupSnapshot sn = (BackupSnapshot)gameSnaps.SelectedItems[0].Tag;
            if (MessageBox.Show(this, "Restore snapshot '" + sn.Name + "' (" + sn.Earned + "/" + sn.Total + " trophies) for " + currentGame.Title + "?\n\nA before-* safety backup will be saved first. Close the game completely on the PS5.", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
            try
            {
                byte[] raw = File.ReadAllBytes(sn.FullPath);
                await onRestoreBytes(raw);
                ChangedConsole = true;
                if (onStatus != null) onStatus("Restored snapshot '" + sn.Name + "'.");
                RefreshAll();
            }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error); }
        }

        void SaveSelectedGameSnapshotCopy()
        {
            if (gameSnaps.SelectedItems.Count != 1 || currentGame == null) return;
            BackupSnapshot sn = (BackupSnapshot)gameSnaps.SelectedItems[0].Tag;
            string slug = BackupManager.SafeSlug(currentGame.Title, 40);
            string fname = (slug.Length > 0 ? slug + "_" : "") + currentGame.Set + "_" + sn.Name.Replace(' ', '_') + "_TRPTITLE.DAT";
            SaveBytesDialog(fname, File.ReadAllBytes(sn.FullPath));
        }

        void DeleteSelectedGameSnapshot()
        {
            if (gameSnaps.SelectedItems.Count != 1 || currentGame == null) return;
            BackupSnapshot sn = (BackupSnapshot)gameSnaps.SelectedItems[0].Tag;
            if (MessageBox.Show(this, "Delete snapshot '" + sn.Name + "' for " + currentGame.Title + "?", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
            try { BackupManager.DeleteSnapshot(backupsRoot, sn.Name, currentGame.User, currentGame.Set); RefreshAll(); }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error); }
        }

        void RunVerify(string snapName)
        {
            verifyOut.Text = "Verifying SHA-256 checksums...";
            BackupVerifyResult vr = BackupManager.Verify(backupsRoot, snapName);
            verifyOut.Text = "Checked: " + vr.TotalFiles + " files (" + BackupManager.FormatBytes(vr.TotalBytes) + ")\r\n" +
                             "Valid:   " + vr.ValidFiles + "\r\n" +
                             "Corrupt: " + vr.CorruptFiles + "\r\n\r\n" +
                             vr.Details;
        }

        void SaveBytesDialog(string defaultName, byte[] data)
        {
            if (data == null) return;
            using (var dlg = new SaveFileDialog { FileName = defaultName, Filter = "Trophy file (*.DAT)|*.DAT|All files (*.*)|*.*" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    File.WriteAllBytes(dlg.FileName, data);
                    if (onStatus != null) onStatus("Saved " + dlg.FileName);
                }
            }
        }

        void ExportReport(bool csv)
        {
            using (var dlg = new SaveFileDialog { FileName = "ps5_trophies_" + user + (csv ? ".csv" : ".json"), Filter = csv ? "CSV (*.csv)|*.csv" : "JSON (*.json)|*.json" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    bool linked = allGames.Exists(g => g.File != null && g.File.OnPsn);
                    if (csv) BackupManager.ExportCsv(user, allGames, dlg.FileName);
                    else BackupManager.ExportJson(user, linked, allGames, dlg.FileName);
                    if (onStatus != null) onStatus("Exported report to " + dlg.FileName);
                }
            }
        }

        void PickAndInspectFile()
        {
            using (var dlg = new OpenFileDialog { Filter = "Trophy file (*.DAT)|*.DAT|All files (*.*)|*.*" })
            {
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                byte[] raw = File.ReadAllBytes(dlg.FileName);
                var tf = new TrophyFile(raw);
                uploadedBytes = raw;
                uploadedName = Path.GetFileName(dlg.FileName);
                uploadedParsed = tf;

                int earned = tf.Trophies.FindAll(t => t.Earned).Count;
                bool match = currentGame != null && currentGame.File != null && tf.Trophies.Count == currentGame.File.Trophies.Count;
                var sb = new StringBuilder();
                sb.AppendLine("File: " + uploadedName + " (" + BackupManager.FormatBytes(raw.Length) + ")");
                sb.AppendLine("SHA-256: " + BackupManager.Sha256Hex(raw));
                sb.AppendLine("Status: " + (tf.Understood ? "VALID TRPTITLE.DAT" : "INVALID"));
                sb.AppendLine("Shape: " + tf.Shape + "  Hashes: " + tf.Hashes + "  Records: " + tf.Records + "  Masks: " + tf.Masks);
                sb.AppendLine("Trophies: " + earned + " / " + tf.Trophies.Count + (currentGame != null ? " (current on PS5: " + currentGame.EarnedCount + "/" + currentGame.TotalCount + ")" : ""));
                sb.AppendLine("Has PSN trophies: " + tf.OnPsn);
                sb.AppendLine("Report: " + tf.Report);
                if (currentGame != null && !match) sb.AppendLine("WARNING: Trophy count mismatch — restoring to PS5 is disabled.");
                inspectOut.Text = sb.ToString();

                btnSaveUploadedSnap.Enabled = tf.Understood;
                btnRestoreUploaded.Enabled = tf.Understood && match && onRestoreBytes != null;
            }
        }
    }

    public sealed class DiagnosticsForm : Form
    {
        public DiagnosticsForm(string reportText, List<Game> games)
        {
            Text = "TrophyVault — Diagnostics & Parse Reports";
            Font = new Font("Segoe UI", 9.5f);
            ClientSize = new Size(780, 500);
            StartPosition = FormStartPosition.CenterParent;
            BackColor = UiTheme.Back;
            ForeColor = Color.White;
            KeyPreview = true;
            HandleCreated += (s, e) => UiTheme.ApplyDarkTitleBar(this);
            KeyDown += (s, e) => { if (e.KeyCode == Keys.Escape) Close(); };

            var sb = new StringBuilder();
            sb.AppendLine("=== Session Report ===");
            sb.AppendLine(string.IsNullOrEmpty(reportText) ? "(No connection report yet)" : reportText);
            if (games != null && games.Count > 0)
            {
                int diff = games.FindAll(g => g.Problem != null).Count;
                sb.AppendLine();
                sb.AppendLine("=== Per-Game Parse Reports (" + games.Count + " games, " + diff + " different) ===");
                foreach (Game g in games)
                {
                    sb.AppendLine((g.Problem == null ? "[OK]   " : "[DIFF] ") + g.Title + " (" + g.Set + (string.IsNullOrEmpty(g.Ppsa) ? "" : " / " + g.Ppsa) + ")");
                    sb.AppendLine("       " + (g.File != null ? g.File.Report : g.Problem));
                }
            }

            var box = new TextBox
            {
                Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Both, WordWrap = false,
                BackColor = Color.FromArgb(6, 18, 36), ForeColor = Color.Gainsboro,
                Font = new Font("Consolas", 9f), Text = sb.ToString().Replace("\r\n", "\n").Replace("\n", "\r\n"),
                Bounds = new Rectangle(12, 12, 756, 434),
                Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right
            };

            var copyBtn = new BlueButton(); UiTheme.Style(copyBtn, "Copy report"); copyBtn.SetBounds(12, 456, 120, 32); copyBtn.Anchor = AnchorStyles.Bottom | AnchorStyles.Left;
            copyBtn.Click += (s, e) => { Clipboard.SetText(box.Text); };
            var saveBtn = new BlueButton(); UiTheme.Style(saveBtn, "Save report.txt..."); saveBtn.SetBounds(140, 456, 145, 32); saveBtn.Anchor = AnchorStyles.Bottom | AnchorStyles.Left;
            saveBtn.Click += (s, e) =>
            {
                using (var dlg = new SaveFileDialog { FileName = "ps5_trophy_diagnostics.txt", Filter = "Text (*.txt)|*.txt" })
                    if (dlg.ShowDialog(this) == DialogResult.OK) File.WriteAllText(dlg.FileName, box.Text);
            };
            var closeBtn = new BlueButton(); UiTheme.Style(closeBtn, "Close"); closeBtn.SetBounds(668, 456, 100, 32); closeBtn.Anchor = AnchorStyles.Bottom | AnchorStyles.Right;
            closeBtn.Click += (s, e) => Close();

            Controls.AddRange(new Control[] { box, copyBtn, saveBtn, closeBtn });
        }
    }

    public sealed class UnlockOptionsForm : Form
    {
        readonly CheckBox chkRandom = new CheckBox();
        readonly DateTimePicker dpFrom = new DateTimePicker();
        readonly DateTimePicker dpTo = new DateTimePicker();
        readonly DateTimePicker dpSingle = new DateTimePicker();
        readonly CheckBox chkCustomSingle = new CheckBox();
        readonly Button btnRollSingle = new BlueButton();
        readonly bool singleMode;

        public bool RandomizeDates { get { return chkRandom.Checked; } }
        public DateTime RangeFromUtc { get { return dpFrom.Value.Date.ToUniversalTime(); } }
        public DateTime RangeToUtc
        {
            get
            {
                DateTime endOfDay = dpTo.Value.Date.AddDays(1).AddSeconds(-1);
                DateTime now = DateTime.Now;
                return (endOfDay > now ? now : endOfDay).ToUniversalTime();
            }
        }
        public bool UseCustomSingleDate { get { return singleMode && chkCustomSingle.Checked && !chkRandom.Checked; } }
        public DateTime CustomSingleUtc { get { return dpSingle.Value.ToUniversalTime(); } }

        public UnlockOptionsForm(string titleText, string summaryText, string warnText, bool isSingleTrophy,
                                 DateTime? existingSingleUtc = null, bool defaultRandomize = false)
        {
            singleMode = isSingleTrophy;
            Text = titleText;
            Font = new Font("Segoe UI", 9.5f);
            ClientSize = new Size(520, isSingleTrophy ? 355 : 318);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            BackColor = UiTheme.Back;
            ForeColor = Color.White;
            KeyPreview = true;
            HandleCreated += (s, e) => UiTheme.ApplyDarkTitleBar(this);
            KeyDown += (s, e) => { if (e.KeyCode == Keys.Escape) { DialogResult = DialogResult.Cancel; Close(); } };

            var lblBody = new Label
            {
                Text = summaryText,
                Location = new Point(16, 14),
                Size = new Size(488, 56),
                ForeColor = Color.FromArgb(241, 245, 249)
            };

            var warnPanel = new Panel
            {
                Location = new Point(16, 74),
                Size = new Size(488, 60),
                BackColor = Color.FromArgb(62, 34, 12),
                BorderStyle = BorderStyle.FixedSingle
            };
            var lblWarn = new Label
            {
                Text = warnText,
                Location = new Point(8, 6),
                Size = new Size(470, 48),
                ForeColor = Color.FromArgb(253, 230, 138),
                Font = new Font("Segoe UI", 8.75f)
            };
            warnPanel.Controls.Add(lblWarn);

            var optPanel = new Panel
            {
                Location = new Point(16, 144),
                Size = new Size(488, isSingleTrophy ? 150 : 112),
                BackColor = UiTheme.Panel,
                BorderStyle = BorderStyle.FixedSingle
            };

            chkRandom.Text = isSingleTrophy
                ? "Randomize unlock date for this trophy"
                : "Randomize unlock dates for these trophies (Platinum always last)";
            chkRandom.Location = new Point(12, 12);
            chkRandom.Size = new Size(462, 24);
            chkRandom.ForeColor = Color.FromArgb(125, 211, 252);
            chkRandom.Font = new Font("Segoe UI", 9.5f, FontStyle.Bold);
            chkRandom.Checked = defaultRandomize;

            var lblFrom = new Label { Text = "From:", Location = new Point(30, 46), AutoSize = true, ForeColor = UiTheme.Muted };
            dpFrom.Format = DateTimePickerFormat.Short;
            dpFrom.Value = DateTime.Now.Date.AddDays(-60);
            dpFrom.Location = new Point(74, 42);
            dpFrom.Size = new Size(130, 25);

            var lblTo = new Label { Text = "To:", Location = new Point(220, 46), AutoSize = true, ForeColor = UiTheme.Muted };
            dpTo.Format = DateTimePickerFormat.Short;
            dpTo.Value = DateTime.Now.Date;
            dpTo.MaxDate = DateTime.Now.Date;
            dpTo.Location = new Point(250, 42);
            dpTo.Size = new Size(130, 25);

            var lblHint = new Label
            {
                Text = "Dates are spread chronologically across the range (never in the future).",
                Location = new Point(30, 74),
                Size = new Size(446, 22),
                ForeColor = UiTheme.Muted,
                Font = new Font("Segoe UI", 8.5f)
            };

            optPanel.Controls.AddRange(new Control[] { chkRandom, lblFrom, dpFrom, lblTo, dpTo, lblHint });

            if (isSingleTrophy)
            {
                chkCustomSingle.Text = "Use exact date & time:";
                chkCustomSingle.Location = new Point(12, 106);
                chkCustomSingle.Size = new Size(170, 24);
                chkCustomSingle.ForeColor = Color.White;
                chkCustomSingle.Checked = existingSingleUtc.HasValue && !defaultRandomize;

                dpSingle.Format = DateTimePickerFormat.Custom;
                dpSingle.CustomFormat = "yyyy-MM-dd HH:mm:ss";
                dpSingle.MaxDate = DateTime.Now.AddMinutes(1);
                dpSingle.Value = existingSingleUtc.HasValue ? existingSingleUtc.Value.ToLocalTime() : DateTime.Now;
                if (dpSingle.Value > dpSingle.MaxDate) dpSingle.Value = DateTime.Now;
                dpSingle.Location = new Point(186, 104);
                dpSingle.Size = new Size(176, 25);

                UiTheme.Style(btnRollSingle, "Pick random");
                btnRollSingle.Location = new Point(370, 103);
                btnRollSingle.Size = new Size(102, 27);
                btnRollSingle.Click += (s, e) =>
                {
                    DateTime start = dpFrom.Value.Date;
                    DateTime end = dpTo.Value.Date.AddDays(1).AddSeconds(-1);
                    if (end > DateTime.Now) end = DateTime.Now;
                    if (start > end) start = end.AddDays(-1);
                    long spanSec = Math.Max(1, (long)(end - start).TotalSeconds);
                    var rng = new Random(Guid.NewGuid().GetHashCode());
                    DateTime pick = start.AddSeconds(rng.NextDouble() * spanSec);
                    if (pick > dpSingle.MaxDate) pick = DateTime.Now;
                    dpSingle.Value = pick;
                    chkRandom.Checked = false;
                    chkCustomSingle.Checked = true;
                };

                chkCustomSingle.CheckedChanged += (s, e) =>
                {
                    if (chkCustomSingle.Checked) chkRandom.Checked = false;
                    dpSingle.Enabled = chkCustomSingle.Checked;
                };
                optPanel.Controls.AddRange(new Control[] { chkCustomSingle, dpSingle, btnRollSingle });
            }

            Action syncEnabled = () =>
            {
                dpFrom.Enabled = dpTo.Enabled = chkRandom.Checked || (isSingleTrophy && btnRollSingle.Enabled);
                if (isSingleTrophy)
                {
                    if (chkRandom.Checked) chkCustomSingle.Checked = false;
                    dpSingle.Enabled = chkCustomSingle.Checked;
                }
            };
            chkRandom.CheckedChanged += (s, e) => syncEnabled();
            syncEnabled();

            int btnY = isSingleTrophy ? 308 : 270;
            var btnCancel = new BlueButton();
            UiTheme.Style(btnCancel, "Cancel");
            btnCancel.SetBounds(300, btnY, 96, 34);
            btnCancel.Click += (s, e) => { DialogResult = DialogResult.Cancel; Close(); };

            var btnOk = new BlueButton();
            UiTheme.Style(btnOk, "Unlock", true);
            btnOk.SetBounds(404, btnY, 100, 34);
            btnOk.Click += (s, e) => { DialogResult = DialogResult.OK; Close(); };

            AcceptButton = btnOk;
            Controls.AddRange(new Control[] { lblBody, warnPanel, optPanel, btnCancel, btnOk });
        }
    }

    public sealed class SingleDateForm : Form
    {
        readonly DateTimePicker dp = new DateTimePicker();
        public DateTime SelectedUtc { get { return dp.Value.ToUniversalTime(); } }

        public SingleDateForm(string trophyName, DateTime? currentUtc)
        {
            Text = "Set Unlock Date — " + trophyName;
            Font = new Font("Segoe UI", 9.5f);
            ClientSize = new Size(410, 148);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            BackColor = UiTheme.Back;
            ForeColor = Color.White;
            KeyPreview = true;
            HandleCreated += (s, e) => UiTheme.ApplyDarkTitleBar(this);
            KeyDown += (s, e) => { if (e.KeyCode == Keys.Escape) { DialogResult = DialogResult.Cancel; Close(); } };

            var lbl = new Label
            {
                Text = "Choose a planned unlock date & time for this trophy:",
                Location = new Point(16, 16),
                Size = new Size(378, 22),
                ForeColor = Color.FromArgb(226, 232, 240)
            };

            dp.Format = DateTimePickerFormat.Custom;
            dp.CustomFormat = "yyyy-MM-dd HH:mm:ss";
            dp.MaxDate = DateTime.Now.AddMinutes(1);
            dp.Value = currentUtc.HasValue ? currentUtc.Value.ToLocalTime() : DateTime.Now.AddDays(-new Random().Next(1, 30));
            if (dp.Value > dp.MaxDate) dp.Value = DateTime.Now;
            dp.Location = new Point(16, 46);
            dp.Size = new Size(256, 26);

            var btnRand = new BlueButton();
            UiTheme.Style(btnRand, "Randomize");
            btnRand.SetBounds(282, 44, 112, 29);
            btnRand.Click += (s, e) =>
            {
                var rng = new Random(Guid.NewGuid().GetHashCode());
                DateTime pick = DateTime.Now.AddMinutes(-5).AddSeconds(-rng.NextDouble() * 60 * 86400);
                if (pick > dp.MaxDate) pick = DateTime.Now;
                dp.Value = pick;
            };

            var btnCancel = new BlueButton();
            UiTheme.Style(btnCancel, "Cancel");
            btnCancel.SetBounds(200, 96, 92, 32);
            btnCancel.Click += (s, e) => { DialogResult = DialogResult.Cancel; Close(); };

            var btnOk = new BlueButton();
            UiTheme.Style(btnOk, "Apply", true);
            btnOk.SetBounds(300, 96, 94, 32);
            btnOk.Click += (s, e) => { DialogResult = DialogResult.OK; Close(); };

            AcceptButton = btnOk;
            Controls.AddRange(new Control[] { lbl, dp, btnRand, btnCancel, btnOk });
        }
    }
}
