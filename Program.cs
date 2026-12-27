// PS5 Trophy Unlocker. SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Net;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace PS5Trophies
{
    static class Program
    {
        [STAThread]
        static void Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm(args.Length > 0 ? args[0] : null));
        }
    }

    // Windows writes the text of a switched-off button too dark to read on blue.
    sealed class BlueButton : Button
    {
        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            if (Enabled) return;
            Rectangle r = ClientRectangle;
            r.Inflate(-2, -2);
            using (var b = new SolidBrush(UiTheme.Dark)) e.Graphics.FillRectangle(b, r);
            TextRenderer.DrawText(e.Graphics, Text, Font, r, Color.FromArgb(100, 116, 139), TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
        }
    }

    public sealed class MainForm : Form
    {
        static readonly Color Back = UiTheme.Back, Dark = UiTheme.Inset, PanelBg = UiTheme.Panel, Line = UiTheme.Line;

        readonly TextBox address = new TextBox(), gameSearch = new TextBox();
        readonly Button connect = new BlueButton(), backupsBtn = new BlueButton(), save = new BlueButton(), logsBtn = new BlueButton();
        readonly Button exportJsonBtn = new BlueButton(), exportCsvBtn = new BlueButton();
        readonly Button gameSnapsBtn = new BlueButton(), gameDlBtn = new BlueButton(), gameUpBtn = new BlueButton();
        readonly Button one = new BlueButton(), every = new BlueButton(), undo = new BlueButton();
        readonly ComboBox users = new ComboBox(), gameSort = new ComboBox(), gameFilter = new ComboBox();
        readonly ComboBox langSel = new ComboBox(), statusFilter = new ComboBox(), gradeFilter = new ComboBox(), groupFilter = new ComboBox();
        readonly CheckBox showHidden = new CheckBox();
        readonly PictureBox gameCover = new PictureBox();
        readonly ImageList trophyIcons = new ImageList();
        readonly ListView games = new ListView(), trophies = new ListView();
        readonly Label status = new Label(), heading = new Label(), subMeta = new Label(), statsLabel = new Label(), backupLabel = new Label();
        readonly ProgressBar levelBar = new ProgressBar();

        readonly string settings = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "PS5TrophyViewer", "address.txt");
        readonly string backups = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "PS5 Trophy Backups");
        readonly StringBuilder report = new StringBuilder();
        readonly HashSet<int> revealedHidden = new HashSet<int>();
        List<Game> all = new List<Game>();
        Ftp ftp; Ps5 ps5; bool busy, updatingCombos;
        string preferredLang = "";
        int loadToken;

        public MainForm(string start)
        {
            Text = "TrophyVault — PS5 Trophy Studio 3.6";
            Font = new Font("Segoe UI", 9.5f);
            AutoScaleMode = AutoScaleMode.Dpi;
            ClientSize = new Size(1200, 740);
            MinimumSize = new Size(1020, 580);
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Back; ForeColor = Color.White;
            KeyPreview = true;
            HandleCreated += (s, e) => UiTheme.ApplyDarkTitleBar(this);
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }

            // Header bar
            var label = new Label { Text = "PS5 IP:", AutoSize = true, Location = new Point(14, 18) };
            address.SetBounds(68, 14, 140, 25); address.ForeColor = Color.Black;
            Style(connect, "Connect"); connect.SetBounds(214, 11, 80, 30);
            var who = new Label { Text = "User:", AutoSize = true, Location = new Point(302, 18) };
            users.SetBounds(342, 14, 408, 25); users.DropDownStyle = ComboBoxStyle.DropDownList; users.Enabled = false; users.ForeColor = Color.Black;
            users.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            users.DropDownWidth = 340;

            Style(backupsBtn, "Backups"); backupsBtn.SetBounds(764, 11, 98, 30); backupsBtn.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            Style(save, "Back up all files"); save.SetBounds(868, 11, 126, 30); save.Anchor = AnchorStyles.Top | AnchorStyles.Right; save.Enabled = false;
            Style(logsBtn, "Logs"); logsBtn.SetBounds(1000, 11, 56, 30); logsBtn.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            Style(exportJsonBtn, "JSON"); exportJsonBtn.SetBounds(1062, 11, 50, 30); exportJsonBtn.Anchor = AnchorStyles.Top | AnchorStyles.Right; exportJsonBtn.Enabled = false;
            Style(exportCsvBtn, "CSV"); exportCsvBtn.SetBounds(1118, 11, 48, 30); exportCsvBtn.Anchor = AnchorStyles.Top | AnchorStyles.Right; exportCsvBtn.Enabled = false;

            // Stats bar (No. 2)
            var statsPanel = new Panel { Bounds = new Rectangle(14, 48, 1152, 32), BackColor = PanelBg, Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            levelBar.SetBounds(8, 10, 90, 12); levelBar.Maximum = 100; levelBar.Value = 0;
            statsLabel.SetBounds(106, 7, 680, 20); statsLabel.Text = "Connect to see PS5 Trophy Level, Platinum / Gold / Silver / Bronze counts, and completion %.";
            statsLabel.ForeColor = Color.FromArgb(220, 234, 255);
            backupLabel.SetBounds(790, 7, 352, 20); backupLabel.Anchor = AnchorStyles.Top | AnchorStyles.Right; backupLabel.TextAlign = ContentAlignment.MiddleRight;
            backupLabel.ForeColor = UiTheme.Muted;
            statsPanel.Controls.AddRange(new Control[] { levelBar, statsLabel, backupLabel });

            // Left pane: PS5 Games search, sort, filter
            gameSearch.SetBounds(14, 88, 185, 25); gameSearch.ForeColor = Color.Black;
            gameSort.SetBounds(205, 88, 112, 25); gameSort.DropDownStyle = ComboBoxStyle.DropDownList;
            gameSort.Items.AddRange(new object[] { "Name", "% High", "% Low", "Most earned", "Backups" }); gameSort.SelectedIndex = 0;
            gameFilter.SetBounds(323, 88, 110, 25); gameFilter.DropDownStyle = ComboBoxStyle.DropDownList;
            gameFilter.Items.AddRange(new object[] { "All", "Incomplete", "100%", "Backed up", "Different" }); gameFilter.SelectedIndex = 0;

            Setup(games, false, "Game", 185, "Trophies", 72, "%", 46, "Check", 62, "Bkp", 42);
            games.SetBounds(14, 118, 419, 540); games.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left;

            // Right pane: Game cover + heading + lang + hidden + snapshots/dl/ul
            gameCover.SetBounds(446, 88, 52, 52); gameCover.SizeMode = PictureBoxSizeMode.Zoom; gameCover.BackColor = Dark; gameCover.BorderStyle = BorderStyle.FixedSingle;
            heading.SetBounds(506, 88, 390, 24); heading.Font = new Font("Segoe UI", 11.5f, FontStyle.Bold); heading.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            heading.Text = "Select a game";
            subMeta.SetBounds(506, 114, 390, 20); subMeta.ForeColor = UiTheme.Muted; subMeta.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;

            Style(gameSnapsBtn, "Snapshots"); gameSnapsBtn.SetBounds(890, 92, 86, 28); gameSnapsBtn.Anchor = AnchorStyles.Top | AnchorStyles.Right; gameSnapsBtn.Enabled = false;
            Style(gameDlBtn, "Save .DAT"); gameDlBtn.SetBounds(982, 92, 82, 28); gameDlBtn.Anchor = AnchorStyles.Top | AnchorStyles.Right; gameDlBtn.Enabled = false;
            Style(gameUpBtn, "Upload .DAT"); gameUpBtn.SetBounds(1070, 92, 88, 28); gameUpBtn.Anchor = AnchorStyles.Top | AnchorStyles.Right; gameUpBtn.Enabled = false;

            // Trophy filter bar
            var fLbl = new Label { Text = "Status:", AutoSize = true, Location = new Point(446, 150) };
            statusFilter.SetBounds(494, 146, 108, 25); statusFilter.DropDownStyle = ComboBoxStyle.DropDownList;
            statusFilter.Items.AddRange(new object[] { "All", "Locked", "Unlocked", "Only on PS5" }); statusFilter.SelectedIndex = 0;

            var gLbl = new Label { Text = "Grade:", AutoSize = true, Location = new Point(610, 150) };
            gradeFilter.SetBounds(656, 146, 92, 25); gradeFilter.DropDownStyle = ComboBoxStyle.DropDownList;
            gradeFilter.Items.AddRange(new object[] { "All", "Platinum", "Gold", "Silver", "Bronze" }); gradeFilter.SelectedIndex = 0;

            groupFilter.SetBounds(756, 146, 112, 25); groupFilter.DropDownStyle = ComboBoxStyle.DropDownList; groupFilter.Visible = false;

            langSel.SetBounds(944, 146, 98, 25); langSel.DropDownStyle = ComboBoxStyle.DropDownList; langSel.Visible = false;
            showHidden.Text = "Show hidden"; showHidden.AutoSize = true; showHidden.Location = new Point(1050, 148); showHidden.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            langSel.Anchor = AnchorStyles.Top | AnchorStyles.Right;

            trophyIcons.ImageSize = new Size(32, 32);
            trophyIcons.ColorDepth = ColorDepth.Depth32Bit;
            InitFallbackIcons();

            Setup(trophies, true, "Trophy", 205, "Type", 72, "Group", 60, "Status", 110, "Unlocked", 122, "How to get it", 190);
            trophies.SmallImageList = trophyIcons;
            trophies.SetBounds(446, 176, 720, 438);
            trophies.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            InitTrophyContextMenu();

            Style(one, "Unlock selected"); one.SetBounds(446, 622, 175, 34);
            Style(every, "Unlock all"); every.SetBounds(629, 622, 175, 34);
            Style(undo, "Restore original"); undo.SetBounds(812, 622, 175, 34);
            var openSnapsBottom = new BlueButton(); Style(openSnapsBottom, "Snapshots / Backups"); openSnapsBottom.SetBounds(995, 622, 171, 34);
            openSnapsBottom.Anchor = AnchorStyles.Bottom | AnchorStyles.Left;
            openSnapsBottom.Click += (s, e) => OpenBackups(Current() != null ? 0 : 1);
            foreach (Button b in new[] { one, every, undo }) { b.Anchor = AnchorStyles.Bottom | AnchorStyles.Left; b.Enabled = false; }

            status.SetBounds(14, 666, 1152, 42); status.Anchor = AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            status.Text = "Start an FTP server on the PS5, type its IP address and press Connect. Shortcuts: Ctrl+B Backups, Ctrl+L Logs, Ctrl+F Search, F5 Reconnect.";

            Controls.AddRange(new Control[] {
                label, address, connect, who, users, backupsBtn, save, logsBtn, exportJsonBtn, exportCsvBtn,
                statsPanel,
                gameSearch, gameSort, gameFilter, games,
                gameCover, heading, subMeta, gameSnapsBtn, gameDlBtn, gameUpBtn,
                fLbl, statusFilter, gLbl, gradeFilter, groupFilter, langSel, showHidden,
                trophies, one, every, undo, openSnapsBottom, status
            });
            AcceptButton = connect;

            try { address.Text = File.ReadAllText(settings).Trim(); } catch { }
            try { preferredLang = File.ReadAllText(settings + ".lang").Trim(); } catch { }

            connect.Click += (s, e) => Run(Connect);
            save.Click += (s, e) => Run(BackUp);
            backupsBtn.Click += (s, e) => OpenBackups(Current() != null ? 0 : 1);
            logsBtn.Click += (s, e) => { using (var d = new DiagnosticsForm(report.ToString(), all)) d.ShowDialog(this); };
            exportJsonBtn.Click += (s, e) => ExportUserReport(false);
            exportCsvBtn.Click += (s, e) => ExportUserReport(true);
            gameSnapsBtn.Click += (s, e) => OpenBackups(0);
            gameDlBtn.Click += (s, e) => DownloadCurrentDat();
            gameUpBtn.Click += (s, e) => OpenBackups(3);
            one.Click += (s, e) => Run(() => Unlock(false));
            every.Click += (s, e) => Run(() => Unlock(true));
            undo.Click += (s, e) => Run(Restore);

            users.SelectedIndexChanged += (s, e) => { if (!busy) Run(LoadUser); };
            games.SelectedIndexChanged += (s, e) => { if (!busy && games.SelectedItems.Count == 1) Run(ShowGame); };
            gameSearch.TextChanged += (s, e) => RenderGames();
            gameSort.SelectedIndexChanged += (s, e) => RenderGames();
            gameFilter.SelectedIndexChanged += (s, e) => RenderGames();
            statusFilter.SelectedIndexChanged += (s, e) => { if (!updatingCombos) Fill(Current()); };
            gradeFilter.SelectedIndexChanged += (s, e) => { if (!updatingCombos) Fill(Current()); };
            groupFilter.SelectedIndexChanged += (s, e) => { if (!updatingCombos) Fill(Current()); };
            showHidden.CheckedChanged += (s, e) => Fill(Current());
            langSel.SelectedIndexChanged += (s, e) =>
            {
                if (updatingCombos || busy || Current() == null) return;
                preferredLang = langSel.SelectedItem as string ?? "";
                try { Directory.CreateDirectory(Path.GetDirectoryName(settings)); File.WriteAllText(settings + ".lang", preferredLang); } catch { }
                Run(() => ReloadGameLang(Current(), preferredLang));
            };
            trophies.DoubleClick += (s, e) =>
            {
                if (trophies.SelectedItems.Count == 1)
                {
                    var t = (Trophy)trophies.SelectedItems[0].Tag;
                    if (t.Hidden && !t.Earned)
                    {
                        if (revealedHidden.Contains(t.Id)) revealedHidden.Remove(t.Id);
                        else revealedHidden.Add(t.Id);
                        Fill(Current());
                    }
                }
            };
            KeyDown += (s, e) =>
            {
                if (e.Control && e.KeyCode == Keys.B) { OpenBackups(Current() != null ? 0 : 1); e.Handled = true; }
                else if (e.Control && e.KeyCode == Keys.L) { using (var d = new DiagnosticsForm(report.ToString(), all)) d.ShowDialog(this); e.Handled = true; }
                else if (e.Control && e.KeyCode == Keys.F) { gameSearch.Focus(); gameSearch.SelectAll(); e.Handled = true; }
                else if (e.KeyCode == Keys.F5 && !busy) { Run(Connect); e.Handled = true; }
            };

            FormClosed += (s, e) => { if (ftp != null) ftp.Dispose(); };
            UpdateBackupSummary();
            if (start != null) { address.Text = start; Shown += (s, e) => Run(Connect); }
        }

        void InitFallbackIcons()
        {
            trophyIcons.Images.Clear();
            trophyIcons.Images.Add("g1", MakeGradeBitmap(Color.FromArgb(165, 243, 252), "P"));
            trophyIcons.Images.Add("g2", MakeGradeBitmap(Color.FromArgb(252, 211, 77), "G"));
            trophyIcons.Images.Add("g3", MakeGradeBitmap(Color.FromArgb(209, 213, 219), "S"));
            trophyIcons.Images.Add("g4", MakeGradeBitmap(Color.FromArgb(217, 154, 108), "B"));
            trophyIcons.Images.Add("g0", MakeGradeBitmap(Color.FromArgb(96, 165, 250), "?"));
        }

        static Bitmap MakeGradeBitmap(Color c, string letter)
        {
            var bmp = new Bitmap(32, 32);
            using (Graphics gr = Graphics.FromImage(bmp))
            {
                gr.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
                gr.Clear(Color.Transparent);
                using (var b = new SolidBrush(Color.FromArgb(55, c))) gr.FillEllipse(b, 2, 2, 28, 28);
                using (var p = new Pen(c, 2f)) gr.DrawEllipse(p, 2, 2, 28, 28);
                using (var f = new Font("Segoe UI", 12f, FontStyle.Bold))
                using (var b = new SolidBrush(c))
                {
                    var sf = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center };
                    gr.DrawString(letter, f, b, new RectangleF(0, 0, 32, 32), sf);
                }
            }
            return bmp;
        }

        static void Style(Button b, string text) { UiTheme.Style(b, text, text == "Connect" || text == "Unlock selected" || text == "Unlock all"); }
        static void Setup(ListView l, bool multi, params object[] columns) { UiTheme.SetupList(l, multi, columns); }

        void UpdateBackupSummary()
        {
            BackupStatsInfo st = BackupManager.Stats(backups);
            backupsBtn.Text = st.SnapshotCount > 0 ? "Backups (" + st.SnapshotCount + ")" : "Backups";
            backupLabel.Text = "Backups: " + st.SnapshotCount + " folders · " + st.FileCount + " files · " + BackupManager.FormatBytes(st.TotalBytes);
        }

        void UpdateStatsBar()
        {
            int ep = 0, eg = 0, es = 0, eb = 0, earned = 0, total = 0;
            foreach (Game g in all)
            {
                ep += g.EarnedGrade(1); eg += g.EarnedGrade(2); es += g.EarnedGrade(3); eb += g.EarnedGrade(4);
                earned += g.EarnedCount; total += g.TotalCount;
            }
            int level, pct;
            BackupManager.CalcTrophyLevel(ep, eg, es, eb, out level, out pct);
            int overall = total > 0 ? (int)(earned * 100L / total) : 0;
            levelBar.Value = Math.Max(0, Math.Min(100, pct));
            statsLabel.Text = string.Format("Lv {0} ({1}% to next)   |   Plat: {2}   Gold: {3}   Silver: {4}   Bronze: {5}   |   {6} / {7} ({8}%)",
                level, pct, ep, eg, es, eb, earned, total, overall);
            UpdateBackupSummary();
        }

        async void Run(Func<Task> work)
        {
            if (busy) return;
            busy = true;
            connect.Enabled = save.Enabled = users.Enabled = one.Enabled = every.Enabled = undo.Enabled = false;
            gameSnapsBtn.Enabled = gameDlBtn.Enabled = gameUpBtn.Enabled = false;
            users.ForeColor = Color.Black; address.ForeColor = Color.Black;
            try { await work(); }
            catch (Exception ex) { status.Text = ex.Message; report.AppendLine("Error: " + ex.Message); if (ftp != null) ftp.Dispose(); }
            busy = false;
            connect.Enabled = true; users.Enabled = users.Items.Count > 1;
            bool hasAny = all.Exists(g => g.Data != null);
            save.Enabled = exportJsonBtn.Enabled = exportCsvBtn.Enabled = hasAny;
            Game now = Current();
            bool writable = now != null;
            one.Enabled = every.Enabled = writable && now.File != null && now.File.PacksFit;
            undo.Enabled = writable && now.Data != null && File.Exists(Ps5.OriginalOf(now, backups));
            gameSnapsBtn.Enabled = gameDlBtn.Enabled = gameUpBtn.Enabled = writable;
            UpdateBackupSummary();
        }

        string CurrentUserId()
        {
            var ui = users.SelectedItem as UserInfo;
            return ui != null ? ui.Id : (users.SelectedItem as string ?? "");
        }

        string CurrentUserLabel()
        {
            return users.SelectedItem != null ? users.SelectedItem.ToString() : "";
        }

        void OpenBackups(int startTab)
        {
            Game g = Current();
            string user = CurrentUserId();
            using (var dlg = new BackupManagerForm(
                backups, user, all, g, report.ToString(),
                async raw =>
                {
                    if (g == null || ps5 == null) throw new InvalidOperationException("Connect to the PS5 and select a game first.");
                    await Task.Run(() => ps5.Replace(g, raw, backups));
                    g.SnapshotCount = BackupManager.CountGameSnapshots(backups, g.User, g.Set);
                },
                msg => status.Text = msg,
                startTab))
            {
                dlg.ShowDialog(this);
                if (dlg.ChangedConsole && g != null)
                {
                    UpdateStatsBar();
                    RenderGames();
                    Fill(g);
                }
                else UpdateBackupSummary();
            }
        }

        void DownloadCurrentDat()
        {
            Game g = Current();
            if (g == null || g.Data == null) return;
            string slug = BackupManager.SafeSlug(g.Title, 40);
            string fname = (slug.Length > 0 ? slug + "_" : "") + g.Set + "_TRPTITLE.DAT";
            using (var dlg = new SaveFileDialog { FileName = fname, Filter = "Trophy file (*.DAT)|*.DAT|All files (*.*)|*.*" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    File.WriteAllBytes(dlg.FileName, g.Data);
                    status.Text = "Saved " + dlg.FileName;
                }
            }
        }

        void ExportUserReport(bool csv)
        {
            string user = CurrentUserId();
            if (string.IsNullOrEmpty(user)) user = "ps5";
            using (var dlg = new SaveFileDialog { FileName = "ps5_trophies_" + user + (csv ? ".csv" : ".json"), Filter = csv ? "CSV (*.csv)|*.csv" : "JSON (*.json)|*.json" })
            {
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    if (csv) BackupManager.ExportCsv(user, all, dlg.FileName);
                    else BackupManager.ExportJson(user, Linked(), all, dlg.FileName);
                    status.Text = "Exported trophy report to " + dlg.FileName;
                }
            }
        }

        async Task Connect()
        {
            string[] part = address.Text.Trim().Split(':');
            IPAddress ip; int port = 0;
            if (part.Length > 2 || !IPAddress.TryParse(part[0], out ip) || part[0].Split('.').Length != 4 || (part.Length == 2 && (!int.TryParse(part[1], out port) || port < 1 || port > 65535)))
            { status.Text = "Type the PS5's IP address, like 192.168.1.50. You can add the FTP port too, like 192.168.1.50:2121."; return; }
            status.Text = "Connecting...";
            all = new List<Game>(); games.Items.Clear(); trophies.Items.Clear(); users.Items.Clear(); heading.Text = "Select a game"; subMeta.Text = ""; gameCover.Image = null;
            report.Clear(); report.AppendLine("TrophyVault 3.6");
            if (ftp != null) ftp.Dispose();
            int[] ports = port > 0 ? new[] { port } : new[] { 2121, 1337 };
            string last = "";
            List<UserInfo> found = null;
            foreach (int p in ports)
            {
                var f = new Ftp(part[0], p);
                try { found = await Task.Run(() => { f.Open(); return new Ps5(f).UserInfos(part[0]); }); ftp = f; report.AppendLine("FTP port " + p + ", " + f.Greeting); break; }
                catch (Exception ex) { last = ex.Message; f.Dispose(); }
            }
            if (found == null) { status.Text = last + " Check that the PS5 is on, jailbroken, and running an FTP server."; return; }
            try { Directory.CreateDirectory(Path.GetDirectoryName(settings)); File.WriteAllText(settings, address.Text.Trim()); } catch { }
            ps5 = new Ps5(ftp);
            if (found.Count == 0) { status.Text = "Connected, but the FTP server shows no users in /user/home."; return; }
            string before = "";
            try { before = File.ReadAllText(settings + ".user").Trim(); } catch { }
            int pick = 0;
            for (int i = 0; i < found.Count; i++)
            {
                users.Items.Add(found[i]);
                report.AppendLine("User: " + found[i].ToString());
                if (string.Equals(found[i].Id, before, StringComparison.OrdinalIgnoreCase)) pick = i;
            }
            users.SelectedIndex = pick;
            await LoadUser();
        }

        async Task LoadUser()
        {
            string user = CurrentUserId();
            if (string.IsNullOrEmpty(user)) return;
            try { File.WriteAllText(settings + ".user", user); } catch { }
            games.Items.Clear(); trophies.Items.Clear(); heading.Text = "Select a game"; subMeta.Text = ""; gameCover.Image = null;
            status.Text = "Reading PS5 trophy lists for " + CurrentUserLabel() + "...";
            all = await Task.Run(() => ps5.Games(user));
            Dictionary<string, TitleInfo> infos = null;
            string problem = null;
            if (all.Count > 0)
            {
                await Task.Run(() => { try { infos = ps5.TitleInfos(); } catch (Exception ex) { problem = ex.Message; } });
                if (problem != null) report.AppendLine("PS5 game names: " + problem);
                int n = 0;
                foreach (Game g in all)
                {
                    TitleInfo ti;
                    if (infos != null && infos.TryGetValue(g.Set, out ti)) { g.Title = ti.Title; g.Ppsa = ti.Ppsa; }
                    status.Text = "Reading " + ++n + " of " + all.Count + ": " + g.Title;
                    await Task.Run(() => ps5.Load(g));
                    g.SnapshotCount = BackupManager.CountGameSnapshots(backups, g.User, g.Set);
                    report.AppendLine(g.Set + (string.IsNullOrEmpty(g.Ppsa) ? "" : " (" + g.Ppsa + ")") + ": " + (g.Problem ?? "OK") + ", " + g.File.Report);
                }
            }

            if (all.Count == 0) { UpdateStatsBar(); status.Text = "This user has no PS5 trophies on the console. Try another user in the list."; return; }
            UpdateStatsBar();
            RenderGames();
            int ps5Good = all.FindAll(g => g.Problem == null).Count;
            status.Text = ps5Good + " of " + all.Count + " PS5 games understood for " + CurrentUserLabel() + ".";
        }

        void RenderGames()
        {
            string q = gameSearch.Text.Trim().ToLowerInvariant();
            string gf = gameFilter.SelectedItem as string ?? "All";
            string gs = gameSort.SelectedItem as string ?? "Name";
            Game prev = Current();

            var list = all.FindAll(g =>
            {
                if (!string.IsNullOrEmpty(q))
                {
                    bool hit = (g.Title ?? "").ToLowerInvariant().Contains(q) ||
                               (g.Set ?? "").ToLowerInvariant().Contains(q) ||
                               (g.Ppsa ?? "").ToLowerInvariant().Contains(q);
                    if (!hit) return false;
                }
                if (gf == "Incomplete") return g.TotalCount > 0 && g.EarnedCount < g.TotalCount;
                if (gf == "100%") return g.TotalCount > 0 && g.EarnedCount >= g.TotalCount;
                if (gf == "Backed up") return g.SnapshotCount > 0;
                if (gf == "Different") return g.Problem != null;
                return true;
            });

            list.Sort((a, b) =>
            {
                double pa = a.TotalCount > 0 ? (double)a.EarnedCount / a.TotalCount : 0;
                double pb = b.TotalCount > 0 ? (double)b.EarnedCount / b.TotalCount : 0;
                if (gs == "% High") { int c = pb.CompareTo(pa); return c != 0 ? c : string.Compare(a.Title, b.Title, StringComparison.CurrentCultureIgnoreCase); }
                if (gs == "% Low") { int c = pa.CompareTo(pb); return c != 0 ? c : string.Compare(a.Title, b.Title, StringComparison.CurrentCultureIgnoreCase); }
                if (gs == "Most earned") { int c = b.EarnedCount.CompareTo(a.EarnedCount); return c != 0 ? c : string.Compare(a.Title, b.Title, StringComparison.CurrentCultureIgnoreCase); }
                if (gs == "Backups") { int c = b.SnapshotCount.CompareTo(a.SnapshotCount); return c != 0 ? c : string.Compare(a.Title, b.Title, StringComparison.CurrentCultureIgnoreCase); }
                return string.Compare(a.Title, b.Title, StringComparison.CurrentCultureIgnoreCase);
            });

            games.BeginUpdate();
            games.Items.Clear();
            foreach (Game g in list)
            {
                int pct = g.TotalCount > 0 ? (int)(g.EarnedCount * 100L / g.TotalCount) : 0;
                var i = new ListViewItem(new[] {
                    g.Title,
                    g.EarnedCount + "/" + g.TotalCount,
                    pct + "%",
                    g.Problem == null ? "OK" : "Diff",
                    g.SnapshotCount > 0 ? g.SnapshotCount.ToString() : "-"
                })
                {
                    Tag = g,
                    ToolTipText = g.Title + "\n" + g.Set + (string.IsNullOrEmpty(g.Ppsa) ? "" : " · " + g.Ppsa) + (g.Problem == null ? "" : "\n" + g.Problem)
                };
                if (g.Problem != null) i.ForeColor = Color.Orange;
                else if (g.PlatinumEarned) i.ForeColor = Color.FromArgb(165, 243, 252);
                if (prev != null && g.Set == prev.Set) i.Selected = true;
                games.Items.Add(i);
            }
            games.EndUpdate();
        }

        Game Current() { return games.SelectedItems.Count == 1 ? (Game)games.SelectedItems[0].Tag : null; }
        bool Linked() { return all.Exists(g => g.File != null && g.File.OnPsn); }
        bool Sure(string text) { return MessageBox.Show(this, text, Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) == DialogResult.Yes; }

        void InitTrophyContextMenu()
        {
            var menu = new ContextMenuStrip { BackColor = UiTheme.Panel, ForeColor = Color.White };
            var miUnlock = new ToolStripMenuItem("Unlock selected…") { ForeColor = Color.White };
            var miRand = new ToolStripMenuItem("Randomize date for selected trophy(ies)") { ForeColor = Color.FromArgb(125, 211, 252) };
            var miRandNow = new ToolStripMenuItem("Unlock selected with random date…") { ForeColor = Color.FromArgb(125, 211, 252) };
            var miCustom = new ToolStripMenuItem("Set custom date for this trophy…") { ForeColor = Color.White };
            var miClear = new ToolStripMenuItem("Clear planned date") { ForeColor = UiTheme.Muted };

            menu.Opening += (s, e) =>
            {
                Game g = Current();
                bool canWrite = g != null && g.File != null && g.File.PacksFit;
                int lockedSel = 0;
                int plannedSel = 0;
                if (g != null)
                {
                    foreach (ListViewItem li in trophies.SelectedItems)
                    {
                        var t = li.Tag as Trophy;
                        if (t != null && !t.Earned)
                        {
                            lockedSel++;
                            if (g.PlannedDates.ContainsKey(t.Id)) plannedSel++;
                        }
                    }
                }
                miUnlock.Enabled = canWrite && lockedSel > 0;
                miRand.Enabled = canWrite && lockedSel > 0;
                miRandNow.Enabled = canWrite && lockedSel > 0;
                miCustom.Enabled = canWrite && lockedSel == 1;
                miClear.Enabled = canWrite && plannedSel > 0;
            };

            miUnlock.Click += (s, e) => Run(() => Unlock(false, false));
            miRandNow.Click += (s, e) => Run(() => Unlock(false, true));
            miRand.Click += (s, e) =>
            {
                Game g = Current();
                if (g == null || g.File == null) return;
                var ids = new List<int>();
                foreach (ListViewItem li in trophies.SelectedItems)
                {
                    var t = li.Tag as Trophy;
                    if (t != null && !t.Earned) ids.Add(t.Id);
                }
                if (ids.Count == 0) return;
                Dictionary<int, DateTime> rnd = TrophyFile.GenerateRandomDates(g.File.Trophies, ids);
                foreach (KeyValuePair<int, DateTime> kv in rnd) g.PlannedDates[kv.Key] = kv.Value;
                Fill(g);
                status.Text = "Assigned randomized unlock date" + (rnd.Count == 1 ? "" : "s") + " for " + rnd.Count + " troph" + (rnd.Count == 1 ? "y" : "ies") + ". Click Unlock selected/all to apply.";
            };
            miCustom.Click += (s, e) =>
            {
                Game g = Current();
                if (g == null || trophies.SelectedItems.Count != 1) return;
                var t = trophies.SelectedItems[0].Tag as Trophy;
                if (t == null || t.Earned) return;
                DateTime existing;
                bool has = g.PlannedDates.TryGetValue(t.Id, out existing);
                using (var dlg = new SingleDateForm(t.Name, has ? (DateTime?)existing : null))
                {
                    if (dlg.ShowDialog(this) == DialogResult.OK)
                    {
                        g.PlannedDates[t.Id] = dlg.SelectedUtc;
                        Fill(g);
                        status.Text = "Planned custom date for '" + t.Name + "': " + dlg.SelectedUtc.ToLocalTime().ToString("yyyy-MM-dd HH:mm");
                    }
                }
            };
            miClear.Click += (s, e) =>
            {
                Game g = Current();
                if (g == null) return;
                foreach (ListViewItem li in trophies.SelectedItems)
                {
                    var t = li.Tag as Trophy;
                    if (t != null) g.PlannedDates.Remove(t.Id);
                }
                Fill(g);
                status.Text = "Cleared planned date(s).";
            };

            menu.Items.AddRange(new ToolStripItem[] { miUnlock, miRandNow, new ToolStripSeparator(), miRand, miCustom, miClear });
            trophies.ContextMenuStrip = menu;
        }

        async Task Unlock(bool whole, bool defaultRandom = false)
        {
            Game g = Current();
            if (g == null) return;
            var ids = new List<int>();
            if (whole) foreach (Trophy t in g.File.Trophies) { if (!t.Earned) ids.Add(t.Id); }
            else foreach (ListViewItem i in trophies.SelectedItems) { var t = (Trophy)i.Tag; if (!t.Earned) ids.Add(t.Id); }
            if (ids.Count == 0) { status.Text = whole ? "Everything in this game is already unlocked." : "Click a locked trophy first. Hold Ctrl to choose more than one."; return; }
            Trophy top = g.File.Trophies.Find(t => t.Grade == 1 && ids.Contains(t.Id));
            if (top != null && g.File.Trophies.Exists(t => t.Group == 0 && t.Grade != 1 && !t.Earned && !ids.Contains(t.Id)))
            { status.Text = "The platinum needs all the other trophies of the base game first."; return; }
            bool here = Linked();
            string summary = "Unlock " + ids.Count + (ids.Count == 1 ? " trophy" : " trophies") + " in " + g.Title + " for user " + CurrentUserLabel() + "?\nThe game must be completely closed on the PS5.";
            string warn = here ? "THIS USER HAS BEEN ON PSN.\nThe trophies are unlocked on this PS5 only and are not put in line to be sent. Restore the original before going online."
                               : "Use a PS5 user without a PSN account. Trophies are marked as waiting for PSN, so going online can lead to a ban. Restore the original before that.";

            DateTime? existingSingle = null;
            DateTime tmpDt;
            if (ids.Count == 1 && g.PlannedDates.TryGetValue(ids[0], out tmpDt)) existingSingle = tmpDt;

            Dictionary<int, DateTime> useDates = null;
            using (var dlg = new UnlockOptionsForm(whole ? "Unlock All Trophies" : "Unlock Selected Trophies", summary, warn, ids.Count == 1, existingSingle, defaultRandom))
            {
                if (dlg.ShowDialog(this) != DialogResult.OK) { status.Text = "Nothing was changed."; return; }
                if (dlg.RandomizeDates)
                {
                    useDates = TrophyFile.GenerateRandomDates(g.File.Trophies, ids, dlg.RangeFromUtc, dlg.RangeToUtc);
                }
                else if (dlg.UseCustomSingleDate && ids.Count == 1)
                {
                    useDates = new Dictionary<int, DateTime>();
                    useDates[ids[0]] = dlg.CustomSingleUtc;
                }
                else if (g.PlannedDates.Count > 0)
                {
                    useDates = new Dictionary<int, DateTime>();
                    foreach (int id in ids)
                    {
                        DateTime pd;
                        if (g.PlannedDates.TryGetValue(id, out pd)) useDates[id] = pd;
                    }
                    if (useDates.Count == 0) useDates = null;
                }
            }

            status.Text = "Unlocking...";
            await Task.Run(() => ps5.Replace(g, g.File.Unlock(ids, DateTime.UtcNow, here, useDates), backups));
            foreach (int id in ids) g.PlannedDates.Remove(id);
            g.SnapshotCount = BackupManager.CountGameSnapshots(backups, g.User, g.Set);
            report.AppendLine(g.Set + ": unlocked " + ids.Count + (useDates != null ? " (custom/random dates)" : "") + ", " + g.File.Report);
            UpdateStatsBar();
            RenderGames();
            Fill(g);
            status.Text = "Done: " + ids.Count + (ids.Count == 1 ? " trophy" : " trophies") + " unlocked" + (useDates != null ? " with randomized/custom dates" : "") + " and checked. Restart PS5 if the list has not refreshed.";
        }

        async Task Restore()
        {
            Game g = Current();
            if (g == null) return;
            byte[] old = File.ReadAllBytes(Ps5.OriginalOf(g, backups));
            var f = new TrophyFile(old);
            if (!f.Understood) { status.Text = "The saved original is damaged, so it was not used."; return; }
            if (!Sure("Put back the original trophy file of " + g.Title + "?\n\nIt has " + f.Trophies.FindAll(t => t.Earned).Count + " unlocked trophies. Anything unlocked after it was saved is lost.\n\nThe game must be completely closed on the PS5.")) { status.Text = "Nothing was changed."; return; }
            status.Text = "Restoring...";
            await Task.Run(() => ps5.Replace(g, old, backups));
            g.SnapshotCount = BackupManager.CountGameSnapshots(backups, g.User, g.Set);
            UpdateStatsBar();
            RenderGames();
            Fill(g);
            status.Text = "The original is back and was checked.";
        }

        async Task ReloadGameLang(Game g, string lang)
        {
            await Task.Run(() => { try { ps5.LoadNames(g, lang); } catch (Exception ex) { report.AppendLine(g.Set + " lang: " + ex.Message); } });
            Fill(g);
        }

        async Task ShowGame()
        {
            Game g = Current();
            if (g == null) return;
            int myToken = ++loadToken;
            revealedHidden.Clear();
            heading.Text = g.Title;
            subMeta.Text = g.Set + (string.IsNullOrEmpty(g.Ppsa) ? "" : " · " + g.Ppsa) + (g.Data != null ? " · " + BackupManager.FormatBytes(g.Data.Length) : "") + " · " + g.SnapshotCount + " snapshot" + (g.SnapshotCount == 1 ? "" : "s");
            gameCover.Image = null;
            InitFallbackIcons();

            await Task.Run(() => { try { ps5.LoadNames(g, preferredLang); } catch (Exception ex) { report.AppendLine(g.Set + " names: " + ex.Message); } });
            if (myToken != loadToken) return;

            // Populate language & group dropdowns
            updatingCombos = true;
            langSel.Items.Clear();
            if (g.Languages.Count > 1)
            {
                foreach (string l in g.Languages) langSel.Items.Add(l);
                int li = langSel.Items.IndexOf(g.UsedLang);
                if (li >= 0) langSel.SelectedIndex = li;
                langSel.Visible = true;
            }
            else langSel.Visible = false;

            var groups = new List<int>();
            foreach (Trophy t in g.File.Trophies) if (!groups.Contains(t.Group)) groups.Add(t.Group);
            groups.Sort();
            groupFilter.Items.Clear();
            if (groups.Count > 1)
            {
                groupFilter.Items.Add("All groups");
                foreach (int gr in groups) groupFilter.Items.Add(gr == 0 ? "Base Game" : "DLC " + gr);
                groupFilter.SelectedIndex = 0;
                groupFilter.Visible = true;
            }
            else groupFilter.Visible = false;
            updatingCombos = false;

            Fill(g);

            if (g.Problem != null) status.Text = "This file is damaged or stored differently, so the app does not change it.";
            else status.Text = Linked() ? "This user has been on PSN. Unlocked trophies stay on this PS5 only and are not put in line to be sent." : "This user has no trophies on PSN.";

            // Stream cover & trophy icons in the background without keeping UI buttons disabled
            LoadIconsInBackground(g, myToken);
        }

        async void LoadIconsInBackground(Game g, int myToken)
        {
            Ps5 localPs5 = ps5;
            if (localPs5 == null || g == null || g.File == null) return;
            try
            {
                byte[] coverBytes = await Task.Run(() => localPs5.LoadGameIcon(g));
                if (IsDisposed || myToken != loadToken) return;
                if (coverBytes != null)
                {
                    using (var ms = new MemoryStream(coverBytes))
                    using (Image tmp = Image.FromStream(ms))
                    {
                        Image old = gameCover.Image;
                        gameCover.Image = new Bitmap(tmp);
                        if (old != null) old.Dispose();
                    }
                }
            }
            catch { }

            var ids = new List<int>();
            foreach (Trophy t in g.File.Trophies) ids.Add(t.Id);
            foreach (int tid in ids)
            {
                if (IsDisposed || myToken != loadToken) return;
                string key = "t_" + tid;
                if (trophyIcons.Images.ContainsKey(key)) continue;
                try
                {
                    byte[] iconBytes = await Task.Run(() => localPs5.LoadTrophyIcon(g, tid));
                    if (IsDisposed || myToken != loadToken) return;
                    if (iconBytes != null)
                    {
                        using (var ms = new MemoryStream(iconBytes))
                        using (Image tmp = Image.FromStream(ms))
                        {
                            trophyIcons.Images.Add(key, new Bitmap(tmp));
                        }
                        foreach (ListViewItem li in trophies.Items)
                        {
                            if (((Trophy)li.Tag).Id == tid) { li.ImageKey = key; break; }
                        }
                    }
                    else if (!string.IsNullOrEmpty(g.UcpDebugSummary) && g.IconsLogged)
                    {
                        string dbg = g.Set + " " + g.UcpDebugSummary;
                        if (report.ToString().IndexOf(dbg, StringComparison.Ordinal) < 0)
                            report.AppendLine(dbg);
                    }
                }
                catch { }
            }
        }

        void Fill(Game g)
        {
            trophies.BeginUpdate();
            trophies.Items.Clear();
            if (g == null || g.File == null) { trophies.EndUpdate(); return; }
            Ps5.MarkOwn(g, backups);

            string sf = statusFilter.SelectedItem as string ?? "All";
            int gf = gradeFilter.SelectedIndex; // 0=All, 1=Plat, 2=Gold, 3=Silver, 4=Bronze
            int grSel = groupFilter.Visible ? groupFilter.SelectedIndex : 0; // 0=All, 1=Base(0), ...

            foreach (Trophy t in g.File.Trophies)
            {
                if (sf == "Locked" && t.Earned) continue;
                if (sf == "Unlocked" && !t.Earned) continue;
                if (sf == "Only on PS5" && !t.Here) continue;
                if (gf > 0 && t.Grade != gf) continue;
                if (grSel > 0)
                {
                    string lbl = groupFilter.Items[grSel].ToString();
                    int wantGr = lbl == "Base Game" ? 0 : int.Parse(lbl.Substring(4));
                    if (t.Group != wantGr) continue;
                }

                bool mask = t.Hidden && !t.Earned && !showHidden.Checked && !revealedHidden.Contains(t.Id);
                string detail = mask ? "(Hidden trophy — check 'Show hidden' or double-click)" : t.Detail;
                string name = t.Hidden ? t.Name + " [Hidden]" : t.Name;
                string key = "t_" + t.Id;
                string imgKey = trophyIcons.Images.ContainsKey(key) ? key : "g" + (t.Grade >= 1 && t.Grade <= 4 ? t.Grade : 0);

                string st = t.Status;
                DateTime plannedUtc = DateTime.MinValue;
                bool hasPlanned = !t.Earned && g.PlannedDates.TryGetValue(t.Id, out plannedUtc);
                string dateText = hasPlanned ? ("Plan: " + plannedUtc.ToLocalTime().ToString("yyyy-MM-dd HH:mm")) : t.Date;
                var item = new ListViewItem(new[] {
                    name, t.GradeName, t.Group == 0 ? "Base" : "DLC " + t.Group, st, dateText, detail
                })
                {
                    Tag = t,
                    ImageKey = imgKey,
                    ToolTipText = name + "\n" + detail + (hasPlanned ? "\nPlanned unlock date: " + plannedUtc.ToLocalTime().ToString("yyyy-MM-dd HH:mm:ss") : (!t.Earned ? "\nRight-click to randomize or set a custom unlock date." : "")),
                    ForeColor = t.Earned ? Color.LightGreen : (hasPlanned ? Color.FromArgb(125, 211, 252) : Color.White)
                };
                trophies.Items.Add(item);
            }
            trophies.EndUpdate();
        }

        async Task BackUp()
        {
            string folder = Path.Combine(backups, "backup_" + DateTime.Now.ToString("yyyy-MM-dd_HH-mm-ss"));
            List<Game> list = all.FindAll(g => g.Data != null);
            await Task.Run(() =>
            {
                foreach (Game g in list) Ps5.Save(g, folder);
                File.WriteAllText(Path.Combine(folder, "report.txt"), report.ToString().Replace("\r\n", "\n").Replace("\n", "\r\n"));
            });
            foreach (Game g in list) g.SnapshotCount = BackupManager.CountGameSnapshots(backups, g.User, g.Set);
            UpdateBackupSummary();
            RenderGames();
            status.Text = list.Count + " trophy files were copied and checked. They are in " + folder;
        }
    }
}
