// PS5 Trophy Unlocker. SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace PS5Trophies
{
    public sealed class BackupSnapshot
    {
        public string Name, Kind, Date, Sha256, FullPath, Title, Ppsa, GamesSummary;
        public long Size;
        public int Earned, Total, FileCount;
        public bool Understood, OnPsn, HasReport;
        public DateTime Mtime;
    }

    public sealed class BackupVerifyResult
    {
        public int TotalFiles, ValidFiles, CorruptFiles;
        public long TotalBytes;
        public string Details;
    }

    public sealed class BackupStatsInfo
    {
        public long TotalBytes;
        public int SnapshotCount, FileCount, OriginalCount;
    }

    public static class BackupManager
    {
        public static string FormatBytes(long b)
        {
            if (b < 1024) return b + " B";
            if (b < 1048576) return (b / 1024.0).ToString("0.0") + " KB";
            if (b < 1073741824) return (b / 1048576.0).ToString("0.00") + " MB";
            return (b / 1073741824.0).ToString("0.00") + " GB";
        }

        public static string Sha256Hex(byte[] data)
        {
            if (data == null) return "";
            using (SHA256 sha = SHA256.Create())
            {
                byte[] h = sha.ComputeHash(data);
                var sb = new StringBuilder(64);
                for (int i = 0; i < h.Length; i++) sb.Append(h[i].ToString("x2"));
                return sb.ToString();
            }
        }

        public static string KindOf(string name)
        {
            if (string.Equals(name, "originals", StringComparison.OrdinalIgnoreCase)) return "original";
            if (name.StartsWith("before", StringComparison.OrdinalIgnoreCase)) return "before";
            if (name.StartsWith("imported", StringComparison.OrdinalIgnoreCase)) return "imported";
            if (name.StartsWith("uploaded", StringComparison.OrdinalIgnoreCase)) return "uploaded";
            if (name.StartsWith("backup", StringComparison.OrdinalIgnoreCase) || (name.Length >= 10 && char.IsDigit(name[0]) && name[4] == '-')) return "backup";
            return "snapshot";
        }

        public static bool IsValidSnapshotName(string name)
        {
            if (string.IsNullOrEmpty(name) || name.Length > 120) return false;
            if (name == "." || name == ".." || name.Contains("..") || name.IndexOfAny(new[] { '/', '\\', ':' }) >= 0) return false;
            return true;
        }

        public static string SafeSlug(string s, int maxLen = 40)
        {
            if (string.IsNullOrEmpty(s)) return "";
            var sb = new StringBuilder();
            bool prevUs = true;
            foreach (char c in s)
            {
                if (sb.Length >= maxLen) break;
                if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
                {
                    sb.Append(c); prevUs = false;
                }
                else if (!prevUs)
                {
                    sb.Append('_'); prevUs = true;
                }
            }
            return sb.ToString().Trim('_');
        }

        public static void WriteGameMeta(string dir, string user, string set, string title, string ppsa, string platform, byte[] data)
        {
            try
            {
                var tf = new TrophyFile(data);
                int earned = tf.Trophies.FindAll(t => t.Earned).Count;
                int total = tf.Trophies.Count;
                string useTitle = string.IsNullOrEmpty(title) ? set : title;
                string ts = DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss");
                var meta = new Dictionary<string, object>();
                meta["title"] = useTitle;
                meta["set"] = set;
                meta["ppsa"] = ppsa ?? "";
                meta["platform"] = string.IsNullOrEmpty(platform) ? "ps5" : platform;
                meta["user"] = user;
                meta["earned"] = earned;
                meta["total"] = total;
                meta["date"] = ts;
                File.WriteAllText(Path.Combine(dir, "meta.json"), new JavaScriptSerializer().Serialize(meta), new UTF8Encoding(false));
                string info = "Game: " + useTitle + "\r\nTrophy Set: " + set + "\r\nTitle ID: " + (string.IsNullOrEmpty(ppsa) ? "-" : ppsa) +
                              "\r\nUser: " + user + "\r\nTrophies: " + earned + " / " + total + "\r\nSaved: " + ts + "\r\n";
                File.WriteAllText(Path.Combine(dir, "GAME_INFO.txt"), info, new UTF8Encoding(false));
            }
            catch { }
        }

        static string ReadMetaTitle(string datPath, string set, Dictionary<string, string> knownTitles, out string ppsa)
        {
            ppsa = "";
            try
            {
                string mp = Path.Combine(Path.GetDirectoryName(datPath), "meta.json");
                if (File.Exists(mp))
                {
                    var d = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(mp, Encoding.UTF8)) as Dictionary<string, object>;
                    object tv, pv;
                    if (d != null && d.TryGetValue("ppsa", out pv) && pv != null) ppsa = pv.ToString();
                    if (d != null && d.TryGetValue("title", out tv) && tv != null && tv.ToString().Length > 0) return tv.ToString();
                }
            }
            catch { }
            string known;
            if (knownTitles != null && knownTitles.TryGetValue(set, out known) && !string.IsNullOrEmpty(known)) return known;
            return set;
        }

        public static List<BackupSnapshot> ListGameSnapshots(string backupsRoot, string user, string set, Dictionary<string, string> knownTitles = null)
        {
            var res = new List<BackupSnapshot>();
            if (!Directory.Exists(backupsRoot) || string.IsNullOrEmpty(user) || string.IsNullOrEmpty(set)) return res;

            foreach (string dir in Directory.GetDirectories(backupsRoot))
            {
                string name = Path.GetFileName(dir);
                if (!IsValidSnapshotName(name)) continue;
                string file = Path.Combine(dir, user, set, "TRPTITLE.DAT");
                if (!File.Exists(file)) continue;

                var fi = new FileInfo(file);
                byte[] raw = File.ReadAllBytes(file);
                var tf = new TrophyFile(raw);
                string ppsa;
                string title = ReadMetaTitle(file, set, knownTitles, out ppsa);
                res.Add(new BackupSnapshot
                {
                    Name = name,
                    Kind = KindOf(name),
                    Date = fi.LastWriteTime.ToString("yyyy-MM-dd HH:mm:ss"),
                    Title = title,
                    Ppsa = ppsa,
                    GamesSummary = title + " (" + set + ")",
                    Size = fi.Length,
                    Mtime = fi.LastWriteTime,
                    Sha256 = Sha256Hex(raw),
                    Earned = tf.Trophies.FindAll(t => t.Earned).Count,
                    Total = tf.Trophies.Count,
                    Understood = tf.Understood,
                    OnPsn = tf.OnPsn,
                    FileCount = 1,
                    FullPath = file
                });
            }
            SortSnapshots(res);
            return res;
        }

        public static List<BackupSnapshot> ListAllSnapshots(string backupsRoot, Dictionary<string, string> knownTitles = null)
        {
            var res = new List<BackupSnapshot>();
            if (!Directory.Exists(backupsRoot)) return res;

            foreach (string dir in Directory.GetDirectories(backupsRoot))
            {
                string name = Path.GetFileName(dir);
                if (!IsValidSnapshotName(name)) continue;
                var di = new DirectoryInfo(dir);
                int files = 0;
                long bytes = 0;
                var names = new List<string>();
                try
                {
                    foreach (string f in Directory.GetFiles(dir, "TRPTITLE.DAT", SearchOption.AllDirectories))
                    {
                        files++;
                        bytes += new FileInfo(f).Length;
                        string set = Path.GetFileName(Path.GetDirectoryName(f));
                        string ppsa;
                        string t = ReadMetaTitle(f, set, knownTitles, out ppsa);
                        if (!names.Contains(t)) names.Add(t);
                    }
                }
                catch { }
                string summary = names.Count == 0 ? "-" :
                                 names.Count <= 3 ? string.Join(", ", names.ToArray()) :
                                 string.Join(", ", names.GetRange(0, 3).ToArray()) + " +" + (names.Count - 3) + " more";
                res.Add(new BackupSnapshot
                {
                    Name = name,
                    Kind = KindOf(name),
                    Date = di.LastWriteTime.ToString("yyyy-MM-dd HH:mm:ss"),
                    Mtime = di.LastWriteTime,
                    Size = bytes,
                    FileCount = files,
                    GamesSummary = summary,
                    HasReport = File.Exists(Path.Combine(dir, "report.txt")),
                    FullPath = dir
                });
            }
            SortSnapshots(res);
            return res;
        }

        static void SortSnapshots(List<BackupSnapshot> list)
        {
            list.Sort((a, b) =>
            {
                bool oa = a.Kind == "original", ob = b.Kind == "original";
                if (oa != ob) return oa ? -1 : 1;
                int c = b.Mtime.CompareTo(a.Mtime);
                return c != 0 ? c : string.Compare(b.Name, a.Name, StringComparison.OrdinalIgnoreCase);
            });
        }

        static void CountDatFiles(string root, ref int files, ref long bytes)
        {
            try
            {
                foreach (string f in Directory.GetFiles(root, "TRPTITLE.DAT", SearchOption.AllDirectories))
                {
                    files++;
                    bytes += new FileInfo(f).Length;
                }
            }
            catch { }
        }

        public static BackupStatsInfo Stats(string backupsRoot)
        {
            var info = new BackupStatsInfo();
            foreach (BackupSnapshot s in ListAllSnapshots(backupsRoot))
            {
                info.SnapshotCount++;
                info.FileCount += s.FileCount;
                info.TotalBytes += s.Size;
                if (s.Kind == "original") info.OriginalCount += s.FileCount;
            }
            return info;
        }

        public static int CountGameSnapshots(string backupsRoot, string user, string set)
        {
            if (!Directory.Exists(backupsRoot)) return 0;
            int count = 0;
            foreach (string dir in Directory.GetDirectories(backupsRoot))
            {
                if (File.Exists(Path.Combine(dir, user, set, "TRPTITLE.DAT"))) count++;
            }
            return count;
        }

        public static BackupVerifyResult Verify(string backupsRoot, string snapshotName = null)
        {
            var res = new BackupVerifyResult();
            string root = string.IsNullOrEmpty(snapshotName) ? backupsRoot : Path.Combine(backupsRoot, snapshotName);
            if (!Directory.Exists(root))
            {
                res.Details = "No backup folder found.";
                return res;
            }

            var log = new StringBuilder();
            foreach (string f in Directory.GetFiles(root, "TRPTITLE.DAT", SearchOption.AllDirectories))
            {
                res.TotalFiles++;
                string rel = f.StartsWith(backupsRoot, StringComparison.OrdinalIgnoreCase)
                    ? f.Substring(backupsRoot.Length).TrimStart('\\', '/')
                    : f;
                try
                {
                    byte[] raw = File.ReadAllBytes(f);
                    res.TotalBytes += raw.Length;
                    var tf = new TrophyFile(raw);
                    if (tf.Understood) res.ValidFiles++;
                    else
                    {
                        res.CorruptFiles++;
                        log.AppendLine("INVALID: " + rel + " (" + tf.Report + ")");
                    }
                }
                catch (Exception ex)
                {
                    res.CorruptFiles++;
                    log.AppendLine("UNREADABLE: " + rel + " (" + ex.Message + ")");
                }
            }
            res.Details = log.Length > 0
                ? log.ToString()
                : (res.TotalFiles > 0 ? "All backup files passed SHA-256 and structure verification." : "No TRPTITLE.DAT backup files found.");
            return res;
        }

        public static void DeleteSnapshot(string backupsRoot, string snapshotName, string user = null, string set = null)
        {
            if (!IsValidSnapshotName(snapshotName)) throw new InvalidOperationException("Invalid snapshot name.");
            if (string.Equals(snapshotName, "originals", StringComparison.OrdinalIgnoreCase))
                throw new InvalidOperationException("Deleting 'originals' backups is blocked for safety.");

            string target;
            if (!string.IsNullOrEmpty(user) && !string.IsNullOrEmpty(set))
            {
                target = Path.Combine(backupsRoot, snapshotName, user, set);
                if (Directory.Exists(target)) Directory.Delete(target, true);
                string udir = Path.Combine(backupsRoot, snapshotName, user);
                if (Directory.Exists(udir) && Directory.GetFileSystemEntries(udir).Length == 0) Directory.Delete(udir);
                string sdir = Path.Combine(backupsRoot, snapshotName);
                if (Directory.Exists(sdir) && Directory.GetFileSystemEntries(sdir).Length == 0) Directory.Delete(sdir);
            }
            else
            {
                target = Path.Combine(backupsRoot, snapshotName);
                if (Directory.Exists(target)) Directory.Delete(target, true);
            }
        }

        static void WriteVerifiedLocal(string path, byte[] data)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            File.WriteAllBytes(path, data);
            byte[] back = File.ReadAllBytes(path);
            if (back.Length != data.Length) throw new IOException("Write verification failed: " + path);
            for (int i = 0; i < data.Length; i++)
                if (back[i] != data[i]) throw new IOException("Write verification failed: " + path);
        }

        public static string SaveUploadedSnapshot(string backupsRoot, string user, string set, byte[] data, string title = null, string ppsa = null)
        {
            string slug = SafeSlug(title, 36);
            string name = "uploaded_" + (slug.Length > 0 ? slug + "_" : set + "_") + DateTime.Now.ToString("yyyy-MM-dd_HH-mm-ss");
            string dir = Path.Combine(backupsRoot, name, user, set);
            string file = Path.Combine(dir, "TRPTITLE.DAT");
            WriteVerifiedLocal(file, data);
            WriteGameMeta(dir, user, set, title, ppsa, "ps5", data);
            return name;
        }

        public static int ExportAllBackups(string backupsRoot, string destRoot, out long bytes)
        {
            bytes = 0;
            if (!Directory.Exists(backupsRoot)) throw new DirectoryNotFoundException("No local backups found yet.");
            string targetRoot = Path.Combine(destRoot, "ps5_trophy_unlocker_backups");
            Directory.CreateDirectory(targetRoot);
            int files = 0;
            foreach (string f in Directory.GetFiles(backupsRoot, "*", SearchOption.AllDirectories))
            {
                string rel = f.Substring(backupsRoot.Length).TrimStart('\\', '/');
                string dst = Path.Combine(targetRoot, rel);
                byte[] data = File.ReadAllBytes(f);
                WriteVerifiedLocal(dst, data);
                if (string.Equals(Path.GetFileName(f), "TRPTITLE.DAT", StringComparison.OrdinalIgnoreCase))
                {
                    files++;
                    bytes += data.Length;
                }
            }
            return files;
        }

        public static int ExportLiveGames(string destRoot, List<Game> games, string reportText, out long bytes, out string outFolder)
        {
            bytes = 0;
            outFolder = Path.Combine(destRoot, "ps5_trophy_unlocker_backups", "backup_" + DateTime.Now.ToString("yyyy-MM-dd_HH-mm-ss"));
            Directory.CreateDirectory(outFolder);
            int files = 0;
            foreach (Game g in games)
            {
                if (g.Data == null) continue;
                string dir = Path.Combine(outFolder, g.User, g.Set);
                string dst = Path.Combine(dir, "TRPTITLE.DAT");
                WriteVerifiedLocal(dst, g.Data);
                WriteGameMeta(dir, g.User, g.Set, g.Title, g.Ppsa, g.Platform, g.Data);
                files++;
                bytes += g.Data.Length;
            }
            if (!string.IsNullOrEmpty(reportText))
                File.WriteAllText(Path.Combine(outFolder, "report.txt"), reportText.Replace("\r\n", "\n").Replace("\n", "\r\n"));
            return files;
        }

        public static int ImportBackupsFrom(string srcRoot, string backupsRoot, out int skipped, out long bytes)
        {
            skipped = 0;
            bytes = 0;
            string check = Path.Combine(srcRoot, "ps5_trophy_unlocker_backups");
            if (Directory.Exists(check)) srcRoot = check;
            if (!Directory.Exists(srcRoot)) throw new DirectoryNotFoundException("Backup folder not found: " + srcRoot);

            Directory.CreateDirectory(backupsRoot);
            int files = 0;
            foreach (string f in Directory.GetFiles(srcRoot, "*", SearchOption.AllDirectories))
            {
                string rel = f.Substring(srcRoot.Length).TrimStart('\\', '/');
                string dst = Path.Combine(backupsRoot, rel);
                if (rel.StartsWith("originals\\", StringComparison.OrdinalIgnoreCase) && File.Exists(dst))
                {
                    skipped++;
                    continue;
                }
                byte[] data = File.ReadAllBytes(f);
                if (string.Equals(Path.GetFileName(f), "TRPTITLE.DAT", StringComparison.OrdinalIgnoreCase))
                {
                    var tf = new TrophyFile(data);
                    if (!tf.Understood) { skipped++; continue; }
                    WriteVerifiedLocal(dst, data);
                    files++;
                    bytes += data.Length;
                }
                else
                {
                    WriteVerifiedLocal(dst, data);
                }
            }
            return files;
        }

        // Sony PS5 Trophy Level formula (Oct 2020)
        public static void CalcTrophyLevel(int plat, int gold, int silver, int bronze, out int level, out int pct)
        {
            int pts = plat * 300 + gold * 90 + silver * 30 + bronze * 15;
            int[][] brackets = new[] {
                new[] { 99, 60 }, new[] { 100, 90 }, new[] { 100, 450 }, new[] { 100, 900 },
                new[] { 100, 1350 }, new[] { 100, 1800 }, new[] { 100, 2250 }, new[] { 100, 2700 },
                new[] { 100, 3150 }, new[] { 99, 3600 }
            };
            level = 1;
            int rem = pts;
            for (int i = 0; i < brackets.Length; i++)
            {
                int steps = brackets[i][0], cost = brackets[i][1];
                int cap = steps * cost;
                if (rem >= cap) { rem -= cap; level += steps; }
                else
                {
                    int add = rem / cost;
                    level += add;
                    rem -= add * cost;
                    pct = Math.Min(100, (int)(rem * 100L / cost));
                    if (level > 999) level = 999;
                    return;
                }
            }
            level = 999;
            pct = 100;
        }

        static string Csv(string s)
        {
            if (s == null) return "\"\"";
            return "\"" + s.Replace("\"", "\"\"").Replace("\r", " ").Replace("\n", " ") + "\"";
        }

        public static void ExportCsv(string user, List<Game> games, string path)
        {
            var sb = new StringBuilder();
            sb.AppendLine("User,Game,NPWR,PPSA,TrophyID,TrophyName,Grade,Group,Hidden,Status,UnlockedDate,Detail");
            foreach (Game g in games)
            {
                if (g.File == null) continue;
                foreach (Trophy t in g.File.Trophies)
                {
                    sb.Append(Csv(user)).Append(',')
                      .Append(Csv(g.Title)).Append(',')
                      .Append(Csv(g.Set)).Append(',')
                      .Append(Csv(g.Ppsa ?? "")).Append(',')
                      .Append(t.Id).Append(',')
                      .Append(Csv(t.Name)).Append(',')
                      .Append(Csv(t.GradeName)).Append(',')
                      .Append(t.Group).Append(',')
                      .Append(t.Hidden ? "Yes" : "No").Append(',')
                      .Append(Csv(t.Status)).Append(',')
                      .Append(Csv(t.Date)).Append(',')
                      .Append(Csv(t.Detail)).AppendLine();
                }
            }
            File.WriteAllText(path, sb.ToString(), new UTF8Encoding(true));
        }

        public static void ExportJson(string user, bool linked, List<Game> games, string path)
        {
            var gameList = new List<object>();
            foreach (Game g in games)
            {
                var tList = new List<object>();
                if (g.File != null)
                {
                    foreach (Trophy t in g.File.Trophies)
                    {
                        var td = new Dictionary<string, object>();
                        td["id"] = t.Id;
                        td["name"] = t.Name;
                        td["grade"] = t.GradeName;
                        td["group"] = t.Group;
                        td["hidden"] = t.Hidden;
                        td["earned"] = t.Earned;
                        td["waiting"] = t.Waiting;
                        td["onlyOnThisPs5"] = t.Here;
                        td["status"] = t.Status;
                        td["date"] = t.Date;
                        td["detail"] = t.Detail;
                        tList.Add(td);
                    }
                }
                var gd = new Dictionary<string, object>();
                gd["set"] = g.Set;
                gd["platform"] = g.Platform;
                gd["ppsa"] = g.Ppsa ?? "";
                gd["title"] = g.Title;
                gd["earned"] = g.EarnedCount;
                gd["total"] = g.TotalCount;
                gd["onPsn"] = g.File != null && g.File.OnPsn;
                gd["understood"] = g.File != null && g.File.Understood;
                gd["trophies"] = tList;
                gameList.Add(gd);
            }
            var root = new Dictionary<string, object>();
            root["user"] = user;
            root["linked"] = linked;
            root["exportedUtc"] = DateTime.UtcNow.ToString("o");
            root["gameCount"] = gameList.Count;
            root["games"] = gameList;
            string json = new JavaScriptSerializer { MaxJsonLength = 32 << 20 }.Serialize(root);
            File.WriteAllText(path, json, new UTF8Encoding(false));
        }
    }
}
