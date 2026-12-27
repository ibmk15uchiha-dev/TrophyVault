// PS5 Trophy Unlocker. SPDX-License-Identifier: GPL-3.0-or-later
// The file layout comes from Trophy Manager by Kauan Silva Lopes (github.com/kauansilvalopes/trophy, GPL-3.0-or-later).
using System;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Text;

namespace PS5Trophies
{
    public sealed class Trophy
    {
        public int Id, Grade, Group;            // 1 platinum, 2 gold, 3 silver, 4 bronze
        public bool Earned, Waiting, Here, Hidden;     // Waiting: marked to be sent to PSN
        public ulong When;
        public string Name, Detail;
        public string GradeName { get { return Grade == 1 ? "Platinum" : Grade == 2 ? "Gold" : Grade == 3 ? "Silver" : Grade == 4 ? "Bronze" : "?"; } }
        public string Status { get { return !Earned ? (Waiting ? "In progress" : "Locked") : Here ? "Only on this PS5" : Waiting ? "Not on PSN yet" : "On PSN"; } }
        public string Date { get { return !Earned ? "" : When == 0 ? "No date" : When * 10 > (ulong)DateTime.MaxValue.Ticks ? "" : new DateTime((long)(When * 10), DateTimeKind.Utc).ToLocalTime().ToString("yyyy-MM-dd HH:mm"); } }
    }

    // TRPTITLE.DAT: a 0x40 byte head, then blocks of 0x400 bytes that are each followed by their SHA-256.
    public sealed class TrophyFile
    {
        const int Head = 0x40, Block = 0x400, Stride = 0x420, RecordsFrom = 0x1C0;
        public readonly List<Trophy> Trophies = new List<Trophy>();
        public bool Shape, Hashes, Records, Masks;
        readonly HashSet<int> summed = new HashSet<int>();                   // empty blocks that do have a checksum
        byte[] stream;                                                       // the file without its checksums
        int head2, title;                                                    // places of the two records that count for the whole game
        readonly Dictionary<int, int> groups = new Dictionary<int, int>();   // the base game is 0, every DLC has its own
        readonly Dictionary<int, int> states = new Dictionary<int, int>();
        public string Report = "";
        // Everything that an unlock would rely on is where it is expected.
        public bool Understood { get { return Shape && Hashes && Records && Masks && Trophies.Count > 0; } }

        static uint U32(byte[] b, int o) { return (uint)(b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]); }
        static ulong U64(byte[] b, int o) { return (ulong)U32(b, o) << 32 | U32(b, o + 4); }

        public TrophyFile(byte[] d)
        {
            if (d == null || d.Length < Head + Stride || (d.Length - Head) % Stride != 0 || d[0] != 'T' || d[1] != '2' || d[2] != 'P' || d[3] != 'D')
            {
                Report = "not the expected shape, size " + (d == null ? 0 : d.Length) + (d != null && d.Length >= 4 ? ", starts with " + BitConverter.ToString(d, 0, 4) : "");
                return;
            }
            Shape = true;
            int blocks = (d.Length - Head) / Stride, wrong = 0;
            byte[] s = new byte[Head + blocks * Block];
            Array.Copy(d, s, Head);
            using (SHA256 sha = SHA256.Create())
                for (int k = 0; k < blocks; k++)
                {
                    int o = Head + k * Stride;
                    Array.Copy(d, o, s, Head + k * Block, Block);
                    bool any = false;
                    for (int i = 0; i < Block && !any; i++) any = d[o + i] != 0;
                    // An empty block has either no checksum or a normal one. The PS5 writes both kinds.
                    bool blank = true;
                    for (int i = 0; i < 32 && blank; i++) blank = d[o + Block + i] == 0;
                    if (!any && blank) continue;
                    if (!any) summed.Add(k);
                    byte[] want = sha.ComputeHash(d, o, Block);
                    for (int i = 0; i < 32; i++) if (want[i] != d[o + Block + i]) { wrong++; break; }
                }
            Hashes = wrong == 0;
            stream = s;

            var grades = new Dictionary<uint, int>();
            var packs = new Dictionary<uint, int>();
            foreach (int o in Find(s, 0x500, 0xC0)) if (o + 0xC0 <= s.Length && U32(s, o + 0x14) >= 1 && U32(s, o + 0x14) <= 4) { grades[U32(s, o + 0x10)] = (int)U32(s, o + 0x14); packs[U32(s, o + 0x10)] = U32(s, o + 0x24) == uint.MaxValue ? 0 : (int)U32(s, o + 0x24); }
            var seen = new HashSet<uint>();
            int odd = 0;
            foreach (int o in Find(s, 0x800, 0x50))
            {
                if (o + 0x50 > s.Length) continue;
                uint id = U32(s, o + 0x10), flags = U32(s, o + 0x14);
                if (id >= 1024 || seen.Contains(id)) continue;
                if ((flags & ~0x11u) != 0) { odd++; continue; }
                seen.Add(id);
                int g, pack; grades.TryGetValue(id, out g); packs.TryGetValue(id, out pack);
                states[(int)id] = o;
                ulong when = U64(s, o + 0x20);
                Trophies.Add(new Trophy { Id = (int)id, Grade = g, Group = pack, When = when, Earned = (flags & 1) != 0, Waiting = (flags & 0x10) != 0, Name = "Trophy " + id, Detail = "" });
            }
            Trophies.Sort((a, b) => a.Id.CompareTo(b.Id));

            List<int> h = Find(s, 0x2, 0x60), r6 = Find(s, 0x600, 0x1F0), r7 = Find(s, 0x700, 0xB0);
            Records = h.Count > 0 && r6.Count > 0 && r7.Count > 0 && r6[0] + 0x190 <= s.Length && r7[0] + 0x50 <= s.Length;
            foreach (int o in r7) if (o + 0xB0 <= s.Length) groups[(int)U32(s, o + 0x10)] = o;
            if (Records) { head2 = h[0]; title = r6[0]; }
            int differ = 0;
            if (Records)
                foreach (Trophy t in Trophies)
                {
                    if (t.Id >= 128) { differ++; continue; }
                    // The first list is every unlocked trophy, the second is everything still to be sent to PSN.
                    if (Bit(s, r6[0] + 0x80, t.Id) != t.Earned || Bit(s, r6[0] + 0x180, t.Id) != t.Waiting) differ++;
                }
            Masks = Records && differ == 0 && odd == 0;
            Report = "size " + d.Length + ", bad hashes " + wrong + ", trophies " + Trophies.Count + ", earned " + Trophies.FindAll(t => t.Earned).Count +
                     ", waiting for PSN " + Trophies.FindAll(t => t.Waiting).Count + ", no grade " + Trophies.FindAll(t => t.Grade == 0).Count + ", odd states " + odd + ", records " + h.Count + "/" + r6.Count + "/" + r7.Count + ", marks that differ " + (Records ? differ.ToString() : "-");
        }

        // Every trophy belongs to a pack whose list agrees with it. Old trophies can be missing in a DLC list, but never the other way round.
        public bool PacksFit
        {
            get { return Understood && Trophies.TrueForAll(t => t.Grade > 0 && groups.ContainsKey(t.Group) && (t.Earned || !Bit(stream, groups[t.Group] + 0x40, t.Id))); }
        }
        public bool OnPsn { get { return Trophies.Exists(t => t.Earned && !t.Waiting); } }

        static void Put32(byte[] b, int o, uint v) { b[o] = (byte)(v >> 24); b[o + 1] = (byte)(v >> 16); b[o + 2] = (byte)(v >> 8); b[o + 3] = (byte)v; }
        static void Put64(byte[] b, int o, ulong v) { Put32(b, o, (uint)(v >> 32)); Put32(b, o + 4, (uint)v); }
        static void Later(byte[] b, int o, ulong v) { if (v > U64(b, o)) Put64(b, o, v); }

        // Generates randomized chronological UTC timestamps for the given locked trophy IDs.
        // Non-platinum trophies are shuffled into random order across [startUtc, endUtc];
        // Platinum (Grade == 1) is always placed last (at least 1 second after the latest non-platinum).
        public static Dictionary<int, DateTime> GenerateRandomDates(IEnumerable<Trophy> trophies, IEnumerable<int> ids, DateTime? startUtc = null, DateTime? endUtc = null)
        {
            var result = new Dictionary<int, DateTime>();
            var idSet = new HashSet<int>(ids);
            var nonPlat = new List<int>();
            var plats = new List<int>();
            long latestEarnedSec = 0;

            foreach (Trophy t in trophies)
            {
                if (t.Earned && t.When > 0)
                {
                    long esec = (long)(t.When / 1000000UL);
                    if (t.Group == 0 && t.Grade != 1 && esec > latestEarnedSec) latestEarnedSec = esec;
                }
                if (t.Earned || !idSet.Contains(t.Id)) continue;
                if (t.Grade == 1) plats.Add(t.Id);
                else nonPlat.Add(t.Id);
            }

            int n = nonPlat.Count + plats.Count;
            if (n == 0) return result;

            DateTime nowUtc = DateTime.UtcNow;
            DateTime end = endUtc.HasValue ? endUtc.Value.ToUniversalTime() : nowUtc.AddMinutes(-5);
            if (end > nowUtc) end = nowUtc;
            DateTime start = startUtc.HasValue ? startUtc.Value.ToUniversalTime() : end.AddDays(-60);
            if (start > end) { DateTime tmp = start; start = end; end = tmp; }

            long startSec = start.Ticks / TimeSpan.TicksPerSecond;
            long endSec = end.Ticks / TimeSpan.TicksPerSecond;

            // If only unlocking Platinum and base game already has earned trophies, stay after them
            if (nonPlat.Count == 0 && plats.Count > 0 && latestEarnedSec > 0 && startSec <= latestEarnedSec)
            {
                startSec = latestEarnedSec + 1;
                if (endSec < startSec) endSec = Math.Min(nowUtc.Ticks / TimeSpan.TicksPerSecond, startSec + 60);
                if (endSec < startSec) startSec = endSec;
            }

            if (endSec - startSec < n)
            {
                startSec = Math.Max(0, endSec - n);
            }

            var rng = new Random(Guid.NewGuid().GetHashCode());
            var pool = new List<long>(n);
            double span = (double)Math.Max(0, endSec - startSec);
            for (int i = 0; i < n; i++)
            {
                long offset = span > 0 ? (long)Math.Floor(rng.NextDouble() * (span + 1.0)) : 0;
                pool.Add(startSec + offset);
            }
            pool.Sort();

            // Enforce strictly increasing seconds (staying <= nowUtc where possible)
            long maxNowSec = nowUtc.Ticks / TimeSpan.TicksPerSecond;
            for (int i = 1; i < pool.Count; i++)
            {
                if (pool[i] <= pool[i - 1]) pool[i] = pool[i - 1] + 1;
            }
            if (pool[pool.Count - 1] > maxNowSec)
            {
                long shift = pool[pool.Count - 1] - maxNowSec;
                for (int i = 0; i < pool.Count; i++) pool[i] = Math.Max(0, pool[i] - shift);
            }

            // Shuffle non-platinum IDs so trophy IDs don't appear in artificial 0,1,2,3 order
            for (int i = nonPlat.Count - 1; i > 0; i--)
            {
                int j = rng.Next(i + 1);
                int tmp = nonPlat[i];
                nonPlat[i] = nonPlat[j];
                nonPlat[j] = tmp;
            }

            int idx = 0;
            foreach (int tid in nonPlat)
                result[tid] = new DateTime(pool[idx++] * TimeSpan.TicksPerSecond, DateTimeKind.Utc);
            foreach (int pid in plats)
                result[pid] = new DateTime(pool[idx++] * TimeSpan.TicksPerSecond, DateTimeKind.Utc);

            return result;
        }

        // The new file with these trophies unlocked. This object itself stays as it was.
        // here: unlocked on this console only, so nothing new is put in line to be sent to PSN.
        // customDates: optional per-trophy UTC unlock timestamps (key = trophy ID).
        public byte[] Unlock(IEnumerable<int> ids, DateTime utc, bool here = false, Dictionary<int, DateTime> customDates = null)
        {
            if (!PacksFit) throw new InvalidOperationException("This game's trophy file is not fully understood, so it is left alone.");
            byte[] s = (byte[])stream.Clone();
            ulong seqWhen = (ulong)(utc.Ticks / 10);
            var asked = new HashSet<int>(ids);
            var order = Trophies.FindAll(t => asked.Contains(t.Id) && !t.Earned && t.Grade != 1);
            order.AddRange(Trophies.FindAll(t => asked.Contains(t.Id) && !t.Earned && t.Grade == 1));      // the platinum last
            ulong maxNonPlat = 0;
            foreach (Trophy t in order)
            {
                int o = states[t.Id], g = groups[t.Group];
                ulong when;
                DateTime customUtc;
                if (customDates != null && customDates.TryGetValue(t.Id, out customUtc))
                {
                    when = (ulong)(customUtc.ToUniversalTime().Ticks / 10);
                    if (t.Grade == 1 && maxNonPlat > 0 && when <= maxNonPlat)
                        when = maxNonPlat + 1000000;
                }
                else
                {
                    when = seqWhen;
                    seqWhen += 1000000;                                                                     // one second apart keeps the order
                }
                if (t.Grade != 1 && when > maxNonPlat) maxNonPlat = when;

                Put32(s, o + 0x14, here ? 0x01u : 0x11u);
                Put32(s, o + 0x18, 0x2000);
                Put64(s, o + 0x20, when);
                Put64(s, o + 0x30, when);
                Array.Copy(new byte[] { 0x55, 0, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0, 1 }, 0, s, o + 0x40, 16);
                byte bit = (byte)(1 << (t.Id % 8));
                foreach (int at in new[] { title + 0x80, g + 0x40 }) s[at + t.Id / 8] |= bit;
                if (here) s[title + 0x180 + t.Id / 8] &= (byte)~bit; else s[title + 0x180 + t.Id / 8] |= bit;
                foreach (int at in new[] { title + 0x40, title + 0x70, g + 0x20 }) Later(s, at, when);
                if (!here && when > U64(s, head2 + 0x20)) { Put64(s, head2 + 0x20, when); Put64(s, head2 + 0x28, 0); }
                Put64(s, head2 + 0x18, U64(s, head2 + 0x18) + 2);
                Put64(s, title + 0x10, U64(s, title + 0x10) + 1);
            }
            byte[] res = Pack(s, summed);
            // Read the result again: exactly the wanted trophies may have changed.
            var check = new TrophyFile(res);
            if (!check.PacksFit || res.Length != Head + (stream.Length - Head) / Block * Stride || check.Trophies.Count != Trophies.Count) throw new InvalidOperationException("The changed file did not pass the check.");
            for (int i = 0; i < Trophies.Count; i++)
                if (check.Trophies[i].Waiting != (Trophies[i].Earned || !asked.Contains(Trophies[i].Id) ? Trophies[i].Waiting : !here) || check.Trophies[i].Id != Trophies[i].Id || check.Trophies[i].Earned != (Trophies[i].Earned || asked.Contains(Trophies[i].Id))) throw new InvalidOperationException("The changed file did not pass the check.");
            return res;
        }

        static byte[] Pack(byte[] s, HashSet<int> summed)
        {
            int blocks = (s.Length - Head) / Block;
            byte[] d = new byte[Head + blocks * Stride];
            Array.Copy(s, d, Head);
            using (SHA256 sha = SHA256.Create())
                for (int k = 0; k < blocks; k++)
                {
                    int from = Head + k * Block, to = Head + k * Stride;
                    Array.Copy(s, from, d, to, Block);
                    bool any = false;
                    for (int i = 0; i < Block && !any; i++) any = s[from + i] != 0;
                    if (any || summed.Contains(k)) Array.Copy(sha.ComputeHash(s, from, Block), 0, d, to + Block, 32);
                }
            return d;
        }

        static bool Bit(byte[] s, int at, int id) { return ((s[at + id / 8] >> (id % 8)) & 1) != 0; }

        static List<int> Find(byte[] s, uint kind, uint size)
        {
            var l = new List<int>();
            for (int o = RecordsFrom; o + 0x20 <= s.Length; o += 16) if (U32(s, o) == kind && U32(s, o + 4) == size) l.Add(o);
            return l;
        }
    }

    // TROPHY.UCP: names and pictures. Only its index and the text for one language are downloaded.
    public static class Catalog
    {
        public sealed class Entry { public string Name; public long Offset, Size; }
        static uint U32(byte[] b, int o) { return (uint)(b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]); }

        public static int IndexSize(byte[] head)
        {
            if (head == null || head.Length < 0x20 || U32(head, 0) != 0xB228C60A) return 0;
            uint n = U32(head, 0x10);
            return n == 0 || n > 1024 ? 0 : 0x60 + (int)n * 64;
        }

        public static List<Entry> Index(byte[] d)
        {
            var l = new List<Entry>();
            int need = IndexSize(d);
            for (int o = 0x60; need > 0 && d.Length >= need && o < need; o += 64)
            {
                int n = 0;
                while (n < 32 && d[o + n] != 0) n++;
                l.Add(new Entry { Name = Encoding.UTF8.GetString(d, o, n), Offset = (long)U32(d, o + 32) << 32 | U32(d, o + 36), Size = (long)U32(d, o + 40) << 32 | U32(d, o + 44) });
            }
            return l;
        }

        public static List<string> Languages(List<Entry> index)
        {
            var langs = new List<string>();
            if (index == null) return langs;
            foreach (Entry e in index)
            {
                if (e.Name != null && e.Name.StartsWith("tropmeta_") && e.Name.EndsWith(".json") && e.Name.Length > 14)
                {
                    string code = e.Name.Substring(9, e.Name.Length - 14);
                    if (!langs.Contains(code)) langs.Add(code);
                }
            }
            return langs;
        }

        public static bool HasImageExt(string name)
        {
            if (string.IsNullOrEmpty(name)) return false;
            return name.EndsWith(".png", StringComparison.OrdinalIgnoreCase) ||
                   name.EndsWith(".jpg", StringComparison.OrdinalIgnoreCase) ||
                   name.EndsWith(".jpeg", StringComparison.OrdinalIgnoreCase) ||
                   name.EndsWith(".webp", StringComparison.OrdinalIgnoreCase);
        }

        static bool IsGroupOrBg(string name)
        {
            return name.StartsWith("group", StringComparison.OrdinalIgnoreCase) ||
                   name.StartsWith("grp", StringComparison.OrdinalIgnoreCase) ||
                   name.StartsWith("gr0", StringComparison.OrdinalIgnoreCase) ||
                   name.StartsWith("gr1", StringComparison.OrdinalIgnoreCase) ||
                   name.StartsWith("bg", StringComparison.OrdinalIgnoreCase) ||
                   name.StartsWith("back", StringComparison.OrdinalIgnoreCase) ||
                   string.Equals(name, "icon0.png", StringComparison.OrdinalIgnoreCase) ||
                   string.Equals(name, "icon.png", StringComparison.OrdinalIgnoreCase);
        }

        static int TrailingImageId(string name)
        {
            if (!HasImageExt(name)) return -1;
            int dot = name.LastIndexOf('.');
            if (dot <= 0) return -1;
            int p = dot;
            while (p > 0 && name[p - 1] >= '0' && name[p - 1] <= '9') p--;
            if (p == dot) return -1;
            int val;
            return int.TryParse(name.Substring(p, dot - p), out val) ? val : -1;
        }

        public static Entry FindIcon(List<Entry> index, int trophyId)
        {
            if (index == null) return null;
            string[] cands;
            if (trophyId < 0)
            {
                cands = new[] { "icon0.png", "group000.png", "gr000.png", "grp000.png", "icon.png" };
            }
            else
            {
                cands = new[] {
                    string.Format("trop{0:D3}.png", trophyId),
                    string.Format("trophy{0:D3}.png", trophyId),
                    string.Format("trophy_{0:D3}.png", trophyId),
                    string.Format("trop_{0:D3}.png", trophyId),
                    string.Format("t_{0:D3}.png", trophyId),
                    string.Format("icon{0:D3}.png", trophyId),
                    string.Format("icon_{0:D3}.png", trophyId),
                    string.Format("trop{0:D4}.png", trophyId),
                    string.Format("trophy{0:D4}.png", trophyId),
                    string.Format("icon{0:D4}.png", trophyId),
                    string.Format("icon_{0:D4}.png", trophyId),
                    string.Format("trop{0}.png", trophyId),
                    string.Format("trophy{0}.png", trophyId),
                    string.Format("{0:D3}.png", trophyId),
                    string.Format("{0:D4}.png", trophyId)
                };
            }
            foreach (string c in cands)
            {
                Entry hit = index.Find(e => string.Equals(e.Name, c, StringComparison.OrdinalIgnoreCase));
                if (hit != null && hit.Size > 8 && hit.Size <= (4 << 20)) return hit;
            }
            if (trophyId >= 0)
            {
                Entry best = null;
                int bestScore = 999;
                foreach (Entry e in index)
                {
                    if (e.Name == null || e.Size <= 8 || e.Size > (4 << 20)) continue;
                    if (!HasImageExt(e.Name) || IsGroupOrBg(e.Name)) continue;
                    if (TrailingImageId(e.Name) == trophyId)
                    {
                        int score = e.Name.StartsWith("trop", StringComparison.OrdinalIgnoreCase) ? 10 :
                                    e.Name.StartsWith("icon", StringComparison.OrdinalIgnoreCase) ? 11 :
                                    e.Name.StartsWith("t", StringComparison.OrdinalIgnoreCase) ? 12 : 20;
                        if (score < bestScore) { bestScore = score; best = e; }
                    }
                }
                if (best != null) return best;
            }
            return null;
        }

        public static bool IsValidImage(byte[] b)
        {
            if (b == null || b.Length < 8) return false;
            if (b[0] == 0x89 && b[1] == (byte)'P' && b[2] == (byte)'N' && b[3] == (byte)'G' &&
                b[4] == 0x0D && b[5] == 0x0A && b[6] == 0x1A && b[7] == 0x0A) return true;
            if (b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return true;
            return false;
        }
    }
}
