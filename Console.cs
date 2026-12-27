// PS5 Trophy Unlocker. SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace PS5Trophies
{
    public sealed class TitleInfo
    {
        public string Title, Ppsa;
    }

    public sealed class UserInfo
    {
        public string Id, DisplayName;
        public bool HasDisplayName;
        public override string ToString()
        {
            if (HasDisplayName && !string.IsNullOrEmpty(DisplayName) && !string.Equals(DisplayName, Id, StringComparison.OrdinalIgnoreCase))
                return DisplayName + " (" + Id + ")";
            return Id;
        }
    }

    public sealed class Game
    {
        public string User, Set, Ppsa, Title, Problem;    // Set is the trophy set number, like NPWR12345_00
        public byte[] Data;
        public TrophyFile File;
        public bool Named;
        public string UsedLang = "";
        public List<string> Languages = new List<string>();
        public List<Catalog.Entry> UcpIndex;
        public int SnapshotCount;
        public bool IconsLogged;
        public Dictionary<int, DateTime> PlannedDates = new Dictionary<int, DateTime>();
        public string UcpDebugSummary = "";
        public string Path { get { return "/user/home/" + User + "/trophy2/nobackup/data/" + Set + "/TRPTITLE.DAT"; } }
        public string UcpPath { get { return "/user/trophy2/nobackup/conf/" + Set + "/TROPHY.UCP"; } }
        public string Platform { get { return "ps5"; } }
        public int EarnedCount { get { return File == null ? 0 : File.Trophies.FindAll(t => t.Earned).Count; } }
        public int TotalCount { get { return File == null ? 0 : File.Trophies.Count; } }
        public int EarnedGrade(int grade) { return File == null ? 0 : File.Trophies.FindAll(t => t.Earned && t.Grade == grade).Count; }
        public bool PlatinumEarned { get { return File != null && File.Trophies.Exists(t => t.Grade == 1 && t.Earned); } }
    }

    // What is where on the console. Works with any FTP server that shows the whole system.
    public sealed class Ps5
    {
        readonly Ftp ftp;
        public Ps5(Ftp ftp) { this.ftp = ftp; }

        public List<string> Users()
        {
            var l = new List<string>();
            foreach (FtpEntry e in ftp.List("/user/home")) if (e.Folder && Regex.IsMatch(e.Name, "^[0-9a-fA-F]{8}$")) l.Add(e.Name);
            return l;
        }

        static string ParseUsernameDat(byte[] raw)
        {
            if (raw == null || raw.Length == 0) return null;
            int end = 0;
            while (end < raw.Length && end < 128 && raw[end] != 0) end++;
            if (end == 0) return null;
            string s = Encoding.UTF8.GetString(raw, 0, end).Trim();
            if (s.Length == 0 || s.Length > 64) return null;
            foreach (char c in s) if (char.IsControl(c)) return null;
            return s;
        }

        static Dictionary<string, string> TryPayloadUserNames(string hostIp)
        {
            var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            if (string.IsNullOrEmpty(hostIp)) return map;
            try
            {
                var req = (System.Net.HttpWebRequest)System.Net.WebRequest.Create("http://" + hostIp + ":8088/api/users");
                req.Timeout = 600;
                req.ReadWriteTimeout = 600;
                using (var resp = req.GetResponse())
                using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8))
                {
                    var d = new JavaScriptSerializer().DeserializeObject(sr.ReadToEnd()) as Dictionary<string, object>;
                    var arr = Get(d, "users") as object[];
                    if (arr == null) return map;
                    foreach (object item in arr)
                    {
                        string id = Get(item, "id") as string;
                        string name = Get(item, "displayName") as string;
                        if (!string.IsNullOrEmpty(id) && !string.IsNullOrEmpty(name) && !string.Equals(id, name, StringComparison.OrdinalIgnoreCase))
                            map[id] = name;
                    }
                }
            }
            catch { }
            return map;
        }

        string ReadDisplayName(string userId, Dictionary<string, string> payloadNames)
        {
            string hit;
            if (payloadNames != null && payloadNames.TryGetValue(userId, out hit) && !string.IsNullOrEmpty(hit))
                return hit;

            string[] namePaths = new[] {
                "/user/home/" + userId + "/username.dat",
                "/user/home/" + userId + "/local/username.dat",
                "/system_data/priv/home/" + userId + "/username.dat",
                "/system_data/priv/home/" + userId + "/local/username.dat"
            };
            foreach (string p in namePaths)
            {
                try
                {
                    string name = ParseUsernameDat(ftp.Read(p, 1024));
                    if (!string.IsNullOrEmpty(name)) return name;
                }
                catch { }
            }

            string[] jsonPaths = new[] {
                "/user/home/" + userId + "/np/online.json",
                "/system_data/priv/home/" + userId + "/np/online.json"
            };
            foreach (string p in jsonPaths)
            {
                try
                {
                    object root = Json(ftp.Read(p, 16384));
                    string onlineId = Get(root, "onlineId") as string;
                    if (!string.IsNullOrEmpty(onlineId)) return onlineId;
                }
                catch { }
            }
            return null;
        }

        public List<UserInfo> UserInfos(string hostIp)
        {
            Dictionary<string, string> payloadNames = TryPayloadUserNames(hostIp);
            var res = new List<UserInfo>();
            foreach (string id in Users())
            {
                string name = ReadDisplayName(id, payloadNames);
                res.Add(new UserInfo
                {
                    Id = id,
                    DisplayName = string.IsNullOrEmpty(name) ? id : name,
                    HasDisplayName = !string.IsNullOrEmpty(name) && !string.Equals(name, id, StringComparison.OrdinalIgnoreCase)
                });
            }
            return res;
        }

        public List<Game> Games(string user)
        {
            var l = new List<Game>();
            foreach (FtpEntry e in ftp.List("/user/home/" + user + "/trophy2/nobackup/data"))
                if (e.Folder && Regex.IsMatch(e.Name, @"^NPWR\d{5}_\d\d$")) l.Add(new Game { User = user, Set = e.Name, Title = e.Name });
            return l;
        }

        public void Load(Game g)
        {
            g.Data = ftp.Read(g.Path, 2 << 20);
            g.File = new TrophyFile(g.Data);
            g.Problem = g.Data == null ? "No trophy file" : g.File.Understood ? null : g.File.Trophies.Count > 0 ? "Readable, but the layout differs" : "Not understood";
        }

        // Game names & PPSA title IDs, by trophy set. Not needed for anything else, so a missing folder is no problem.
        public Dictionary<string, TitleInfo> TitleInfos()
        {
            var names = new Dictionary<string, TitleInfo>();
            foreach (FtpEntry e in ftp.List("/system_data/priv/appmeta"))
            {
                if (!e.Folder || !Regex.IsMatch(e.Name, @"^PPSA\d{5}$")) continue;
                try
                {
                    byte[] bind = ftp.Read("/system_data/priv/appmeta/" + e.Name + "/trophy2/npbind.dat", 1 << 16);
                    if (bind == null) continue;
                    Match m = Regex.Match(Encoding.ASCII.GetString(bind), @"NPWR\d{5}_\d\d");
                    if (!m.Success) continue;
                    byte[] param = ftp.Read("/system_data/priv/appmeta/" + e.Name + "/param.json", 1 << 20) ?? ftp.Read("/user/appmeta/" + e.Name + "/param.json", 1 << 20);
                    names[m.Value] = new TitleInfo { Title = TitleOf(param) ?? e.Name, Ppsa = e.Name };
                }
                catch (InvalidDataException) { }
            }
            return names;
        }

        public Dictionary<string, string> Titles()
        {
            var res = new Dictionary<string, string>();
            foreach (KeyValuePair<string, TitleInfo> kv in TitleInfos()) res[kv.Key] = kv.Value.Title;
            return res;
        }

        static Dictionary<string, object> Json(byte[] b)
        {
            if (b == null) return null;
            try { return new JavaScriptSerializer { MaxJsonLength = 8 << 20 }.DeserializeObject(Encoding.UTF8.GetString(b).TrimStart('\uFEFF').TrimEnd('\0')) as Dictionary<string, object>; }
            catch { return null; }
        }
        static object Get(object o, string key) { var d = o as Dictionary<string, object>; object v; return d != null && d.TryGetValue(key, out v) ? v : null; }

        public static string TitleOf(byte[] param)
        {
            object all = Get(Json(param), "localizedParameters");
            string lang = Get(all, "defaultLanguage") as string ?? "en-US";
            return Get(Get(all, "en-US"), "titleName") as string ?? Get(Get(all, lang), "titleName") as string;
        }

        static bool AsBool(object v)
        {
            if (v is bool) return (bool)v;
            if (v is int) return (int)v != 0;
            if (v is long) return (long)v != 0;
            string s = v as string;
            if (s != null) return string.Equals(s, "true", StringComparison.OrdinalIgnoreCase) || s == "1";
            return false;
        }

        List<Catalog.Entry> EnsureUcpIndex(Game g)
        {
            if (g.UcpIndex != null) return g.UcpIndex;
            string path = g.UcpPath;
            int need = Catalog.IndexSize(ftp.Read(path, 1 << 16, 0, 0x20));
            if (need == 0) { g.UcpIndex = new List<Catalog.Entry>(); return g.UcpIndex; }
            g.UcpIndex = Catalog.Index(ftp.Read(path, 2 << 20, 0, need));
            g.Languages = Catalog.Languages(g.UcpIndex);
            return g.UcpIndex;
        }

        public void LoadNames(Game g, string preferredLang = null)
        {
            if (g.File == null || g.File.Trophies.Count == 0) return;
            if (g.Named && (string.IsNullOrEmpty(preferredLang) || string.Equals(preferredLang, g.UsedLang, StringComparison.OrdinalIgnoreCase))) return;
            List<Catalog.Entry> index = EnsureUcpIndex(g);
            if (index.Count == 0) return;
            Catalog.Entry text = null;
            if (!string.IsNullOrEmpty(preferredLang))
                text = index.Find(e => string.Equals(e.Name, "tropmeta_" + preferredLang + ".json", StringComparison.OrdinalIgnoreCase));
            if (text == null)
                text = index.Find(e => e.Name == "tropmeta_en-US.json") ?? index.Find(e => e.Name == "tropmeta_en-GB.json") ?? index.Find(e => e.Name.StartsWith("tropmeta_"));
            if (text == null || text.Size <= 0 || text.Size > 2 << 20) return;
            var list = Get(Get(Json(ftp.Read(g.UcpPath, 2 << 20, text.Offset, (int)text.Size)), "metadata"), "trophyMetadata") as object[];
            if (list == null) return;
            foreach (object item in list)
            {
                int id;
                if (!int.TryParse(Convert.ToString(Get(item, "id")), out id)) continue;
                Trophy t = g.File.Trophies.Find(x => x.Id == id);
                if (t == null) continue;
                t.Name = Get(item, "name") as string ?? t.Name;
                t.Detail = Get(item, "detail") as string ?? "";
                t.Hidden = AsBool(Get(item, "hidden"));
            }
            if (text.Name.StartsWith("tropmeta_") && text.Name.EndsWith(".json") && text.Name.Length > 14)
                g.UsedLang = text.Name.Substring(9, text.Name.Length - 14);
            g.Named = true;
        }

        public byte[] LoadGameIcon(Game g)
        {
            if (g == null) return null;
            if (!string.IsNullOrEmpty(g.Ppsa))
            {
                string[] paths = new[] {
                    "/system_data/priv/appmeta/" + g.Ppsa + "/icon0.png",
                    "/user/appmeta/" + g.Ppsa + "/icon0.png"
                };
                foreach (string p in paths)
                {
                    try
                    {
                        byte[] img = ftp.Read(p, 4 << 20);
                        if (Catalog.IsValidImage(img)) return img;
                    }
                    catch { }
                }
            }
            return LoadTrophyIcon(g, -1);
        }

        public byte[] LoadTrophyIcon(Game g, int trophyId)
        {
            if (g == null) return null;
            try
            {
                List<Catalog.Entry> index = EnsureUcpIndex(g);
                Catalog.Entry hit = Catalog.FindIcon(index, trophyId);
                if (hit == null)
                {
                    if (trophyId >= 0 && !g.IconsLogged && index.Count > 0)
                    {
                        g.IconsLogged = true;
                        var sb = new StringBuilder();
                        sb.Append("TROPHY.UCP (" + index.Count + " entries): ");
                        for (int i = 0; i < index.Count && i < 25; i++)
                        {
                            if (i > 0) sb.Append(", ");
                            sb.Append(index[i].Name).Append(" (").Append(index[i].Size).Append("B)");
                        }
                        g.UcpDebugSummary = sb.ToString();
                    }
                    return null;
                }
                byte[] img = ftp.Read(g.UcpPath, 4 << 20, hit.Offset, (int)hit.Size);
                if (Catalog.IsValidImage(img)) return img;
                if (trophyId >= 0 && !g.IconsLogged && img != null && img.Length >= 4)
                {
                    g.IconsLogged = true;
                    g.UcpDebugSummary = "Matched '" + hit.Name + "' (" + img.Length + "B) but magic=" + BitConverter.ToString(img, 0, Math.Min(8, img.Length));
                }
                return null;
            }
            catch { return null; }
        }

        static bool Same(byte[] a, byte[] b)
        {
            if (a == null || b == null || a.Length != b.Length) return false;
            for (int i = 0; i < a.Length; i++) if (a[i] != b[i]) return false;
            return true;
        }

        public static string OriginalOf(Game g, string backups) { return Path.Combine(backups, "originals", g.User, g.Set, "TRPTITLE.DAT"); }

        // Puts a new file on the PS5. Copies are kept on the PC first, and the result is read back.
        public void Replace(Game g, byte[] fresh, string backups)
        {
            byte[] now = ftp.Read(g.Path, 2 << 20);
            if (!Same(now, g.Data)) throw new InvalidOperationException("The trophy file changed on the PS5 since it was read. Close the game, press Connect and try again.");
            if (!File.Exists(OriginalOf(g, backups))) Save(g, Path.Combine(backups, "originals"));
            string slug = BackupManager.SafeSlug(g.Title, 36);
            string bname = "before_" + (slug.Length > 0 ? slug + "_" : g.Set + "_") + DateTime.Now.ToString("yyyy-MM-dd_HH-mm-ss");
            Save(g, Path.Combine(backups, bname));
            Exception why = null;
            for (int n = 0; n < 3; n++)
                try
                {
                    ftp.WriteTrophyFile(g.Path, fresh);
                    if (Same(ftp.Read(g.Path, 2 << 20), fresh)) { g.Data = fresh; Refresh(g); return; }
                    why = new IOException("The file on the PS5 is not what was sent.");
                }
                catch (IOException ex) { why = ex; ftp.Dispose(); }
            // It did not work, so the old file goes back.
            bool back = false;
            for (int n = 0; n < 3 && !back; n++)
                try { ftp.WriteTrophyFile(g.Path, now); back = Same(ftp.Read(g.Path, 2 << 20), now); } catch (IOException) { ftp.Dispose(); }
            throw new IOException(why.Message + (back ? " The old file is back in place, nothing was changed." : " IMPORTANT: the old file could not be put back. Do not start the game. Connect again and press Restore original."));
        }

        // Trophies that were locked in the saved original and are not in line for PSN were unlocked with this app.
        public static void MarkOwn(Game g, string backups)
        {
            string file = OriginalOf(g, backups);
            if (g.File == null || !File.Exists(file)) return;
            var old = new TrophyFile(File.ReadAllBytes(file));
            foreach (Trophy t in g.File.Trophies) { Trophy o = old.Trophies.Find(x => x.Id == t.Id); t.Here = o != null && !o.Earned && t.Earned && !t.Waiting; }
        }

        static void Refresh(Game g)
        {
            var old = g.File;
            g.File = new TrophyFile(g.Data);
            foreach (Trophy t in g.File.Trophies) { Trophy o = old.Trophies.Find(x => x.Id == t.Id); if (o != null) { t.Name = o.Name; t.Detail = o.Detail; t.Hidden = o.Hidden; } }
            g.Problem = g.File.Understood ? null : "Not understood";
        }

        // Saves an exact copy, and reads it back from the disk to be sure.
        public static void Save(Game g, string folder)
        {
            string dir = Path.Combine(folder, g.User, g.Set), file = Path.Combine(dir, "TRPTITLE.DAT");
            Directory.CreateDirectory(dir);
            File.WriteAllBytes(file, g.Data);
            byte[] back = File.ReadAllBytes(file);
            bool same = back.Length == g.Data.Length;
            for (int i = 0; same && i < back.Length; i++) same = back[i] == g.Data[i];
            if (!same) throw new IOException("The copy of " + g.Title + " is not right.");
            BackupManager.WriteGameMeta(dir, g.User, g.Set, g.Title, g.Ppsa, g.Platform, g.Data);
        }
    }
}
