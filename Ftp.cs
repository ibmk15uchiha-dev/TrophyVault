// PS5 Trophy Unlocker. SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;

namespace PS5Trophies
{
    public sealed class FtpEntry { public string Name; public bool Folder; public long Size; }

    // Looks and downloads. The only thing it can write is an existing trophy file; it cannot rename or delete.
    public sealed class Ftp : IDisposable
    {
        readonly string host; readonly int port;
        readonly object sync = new object();
        TcpClient control; Stream stream;
        const int Timeout = 8000;
        public string Greeting = "";

        public Ftp(string host, int port) { this.host = host; this.port = port; }

        static TcpClient Dial(string host, int port, int wait)
        {
            var c = new TcpClient(AddressFamily.InterNetwork);
            IAsyncResult r = c.BeginConnect(host, port, null, null);
            if (!r.AsyncWaitHandle.WaitOne(wait)) { c.Close(); throw new IOException("No answer from " + host + " on port " + port + "."); }
            try { c.EndConnect(r); } catch { c.Close(); throw new IOException("Could not connect to " + host + " on port " + port + "."); }
            c.ReceiveTimeout = c.SendTimeout = Timeout;
            return c;
        }

        public void Open(int wait = 5000)
        {
            lock (sync)
            {
                Dispose();
                control = Dial(host, port, wait);
                stream = control.GetStream();
                string text;
                if (Reply(out text) / 100 != 2) throw new IOException("This is not an FTP server.");
                Greeting = text;
                int user = Send("USER anonymous");
                if (user / 100 == 3) user = Send("PASS trophy");
                if (user / 100 != 2) throw new IOException("The FTP server wants a password.");
                Send("TYPE I");
            }
        }

        public void Dispose()
        {
            lock (sync)
            {
                if (stream != null) stream.Dispose();
                if (control != null) control.Close();
                stream = null; control = null;
            }
        }

        string Line()
        {
            var b = new List<byte>();
            for (;;)
            {
                int c = stream.ReadByte();
                if (c < 0) throw new IOException("The PS5 closed the connection.");
                if (c == '\n') return Encoding.UTF8.GetString(b.ToArray()).TrimEnd('\r');
                if (b.Count > 65536) throw new IOException("Unexpected answer from the FTP server.");
                b.Add((byte)c);
            }
        }

        int Reply(out string text)
        {
            text = Line();
            if (text.Length < 3) throw new IOException("Unexpected answer from the FTP server.");
            string head = text.Substring(0, 3);
            if (text.Length > 3 && text[3] == '-')
                for (string l = Line(); ; l = Line()) if (l.StartsWith(head + " ")) break;
            int code;
            return int.TryParse(head, out code) ? code : 0;
        }

        int Send(string command, out string text)
        {
            if (stream == null) Open();
            if (command.IndexOfAny(new[] { '\r', '\n' }) >= 0) throw new IOException("Bad file name.");
            byte[] b = Encoding.UTF8.GetBytes(command + "\r\n");
            stream.Write(b, 0, b.Length);
            return Reply(out text);
        }
        int Send(string command) { string t; return Send(command, out t); }

        TcpClient Passive()
        {
            string t;
            Match m = null;
            if (Send("PASV", out t) / 100 == 2) m = Regex.Match(t, @"(\d+),(\d+),(\d+),(\d+),(\d+),(\d+)");
            if (m == null || !m.Success) throw new IOException("The FTP server does not support passive mode.");
            return Dial(host, int.Parse(m.Groups[5].Value) * 256 + int.Parse(m.Groups[6].Value), Timeout);
        }

        // null when the file does not exist. limit 0 = the whole file.
        public byte[] Read(string path, int max, long offset = 0, int limit = 0)
        {
            lock (sync)
            {
                try { return ReadOnce(path, max, offset, limit); }
                catch (IOException) { Dispose(); return ReadOnce(path, max, offset, limit); }     // one new try on a fresh connection
            }
        }

        byte[] ReadOnce(string path, int max, long offset, int limit)
        {
            using (TcpClient data = Passive())
            {
                if (offset > 0 && Send("REST " + offset) / 100 != 3) return null;
                if (Send("RETR " + path) / 100 != 1) return null;
                var all = new MemoryStream();
                byte[] b = new byte[16384];
                Stream s = data.GetStream();
                for (;;)
                {
                    int n = s.Read(b, 0, b.Length);
                    if (n <= 0) break;
                    if (limit > 0 && all.Length + n >= limit)
                    {
                        all.Write(b, 0, (int)(limit - all.Length));
                        Dispose();                                   // enough: the rest of the file is not needed
                        return all.ToArray();
                    }
                    if (all.Length + n > max) { Dispose(); throw new InvalidDataException("The file is larger than expected."); }
                    all.Write(b, 0, n);
                }
                string t;
                if (Reply(out t) / 100 != 2) throw new IOException("The download was cut off.");
                return all.ToArray();
            }
        }

        public void WriteTrophyFile(string path, byte[] bytes)
        {
            if (!Regex.IsMatch(path, @"^/user/home/[0-9a-fA-F]{8}/trophy2/nobackup/data/NPWR\d{5}_\d\d/TRPTITLE\.DAT$")) throw new InvalidOperationException("This is not a trophy file.");
            lock (sync)
            {
                using (TcpClient data = Passive())
                {
                    if (Send("STOR " + path) / 100 != 1) throw new IOException("The PS5 did not allow the file to be changed.");
                    NetworkStream s = data.GetStream();
                    s.Write(bytes, 0, bytes.Length);
                    data.Client.Shutdown(SocketShutdown.Send);
                }
                string t;
                if (Reply(out t) / 100 != 2) throw new IOException("The upload was cut off.");
            }
        }

        public List<FtpEntry> List(string folder)
        {
            lock (sync)
            {
                List<FtpEntry> l;
                try { l = ListOnce(folder, true); } catch (IOException) { Dispose(); l = ListOnce(folder, true); }
                return l ?? ListOnce(folder, false) ?? new List<FtpEntry>();
            }
        }

        List<FtpEntry> ListOnce(string folder, bool enter)
        {
            if (enter && Send("CWD " + folder) / 100 != 2) return null;
            var text = new MemoryStream();
            using (TcpClient data = Passive())
            {
                if (Send(enter ? "LIST" : "LIST " + folder) / 100 != 1) return null;
                byte[] b = new byte[8192];
                for (int n; (n = data.GetStream().Read(b, 0, b.Length)) > 0 && text.Length < 4 << 20; ) text.Write(b, 0, n);
            }
            string t;
            if (Reply(out t) / 100 != 2) return null;
            var res = new List<FtpEntry>();
            foreach (string line in Encoding.UTF8.GetString(text.ToArray()).Split('\n'))
            {
                FtpEntry e = Parse(line.TrimEnd('\r'));
                if (e != null && e.Name != "." && e.Name != "..") res.Add(e);
            }
            return res;
        }

        // "drwxr-xr-x 1 0 0 12736 Oct 26 13:39 name with spaces"
        public static FtpEntry Parse(string line)
        {
            Match m = Regex.Match(line, @"^([\-dlbcps])\S*\s+\S+\s+\S+\s+\S+\s+(\d+)\s+\S+\s+\S+\s+\S+\s+(.+)$");
            if (!m.Success) return null;
            long size; long.TryParse(m.Groups[2].Value, out size);
            return new FtpEntry { Folder = m.Groups[1].Value == "d", Size = size, Name = m.Groups[3].Value };
        }
    }
}
