// Build with build_win_panel.bat. Place LonkPanel.exe beside totk.exe,
// or pass LonkPanel.exe [commands_file [log_file]].
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

sealed class LonkPanel : Form
{
    [DllImport("user32.dll")] static extern bool RegisterHotKey(IntPtr hwnd, int id, uint modifiers, uint key);
    [DllImport("user32.dll")] static extern bool UnregisterHotKey(IntPtr hwnd, int id);
    [DllImport("user32.dll")] static extern bool ReleaseCapture();
    [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr hwnd, int msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

    const string Duration = " 216000000";
    static readonly Color Mint = Color.FromArgb(122,240,199), Orange = Color.FromArgb(245,158,11);
    static readonly Color Muted = Color.FromArgb(172,181,194), Surface = Color.FromArgb(24,27,32);
    static readonly UTF8Encoding Utf8 = new UTF8Encoding(false);
    readonly string commands, log;
    readonly Timer timer = new Timer();
    readonly Font small = new Font("Segoe UI", 8, FontStyle.Bold);
    readonly Font title = new Font("Segoe UI", 11, FontStyle.Bold);
    readonly List<Pill> pills = new List<Pill>();
    bool hotKey, mini, more;
    Pill hover, pressed;
    ContextMenuStrip popup;
    string mode = "", fire = "—", sound = "—", freshness = "Offline";
    bool brain, nemesis;
    string previous = "", latest = "", toast = "";
    bool warning;
    DateTime toastUntil;

    [STAThread]
    static void Main(string[] args)
    {
        SetProcessDPIAware();
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new LonkPanel(args));
    }

    LonkPanel(string[] args)
    {
        string root = AppDomain.CurrentDomain.BaseDirectory;
        commands = args.Length > 0 ? args[0] : Path.Combine(root, @"profile\sdcard\lonk\commands.txt");
        log = args.Length > 1 ? args[1] : Path.Combine(root, @"logs\totk.log");
        Text = "Lonk HUD";
        FormBorderStyle = FormBorderStyle.None;
        StartPosition = FormStartPosition.Manual;
        TopMost = ShowInTaskbar = DoubleBuffered = true;
        BackColor = Surface;
        Opacity = .94;
        Font = new Font("Segoe UI", 9, FontStyle.Bold);
        Rectangle screen = Screen.PrimaryScreen.WorkingArea;
        Bounds = new Rectangle(screen.Right - 388, screen.Top + 24, 364, 340);
        LayoutPanel();
        timer.Interval = 150;
        timer.Tick += delegate { Poll(); };
        timer.Start();
    }

    protected override CreateParams CreateParams
    {
        get { CreateParams p = base.CreateParams; p.ExStyle |= 0x08000000; return p; }
    }
    protected override bool ShowWithoutActivation { get { return true; } }
    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        hotKey = RegisterHotKey(Handle, 1, 0x4001, (uint)Keys.L);
    }
    protected override void OnHandleDestroyed(EventArgs e)
    {
        if (hotKey) UnregisterHotKey(Handle, 1);
        base.OnHandleDestroyed(e);
    }
    protected override void OnFormClosed(FormClosedEventArgs e)
    {
        timer.Dispose();
        if (popup != null) popup.Dispose();
        small.Dispose();
        title.Dispose();
        base.OnFormClosed(e);
    }
    protected override void WndProc(ref Message m)
    {
        if (m.Msg == 0x21) { m.Result = (IntPtr)3; return; } // WM_MOUSEACTIVATE
        if (m.Msg == 0x312 && m.WParam == (IntPtr)1) { if (Visible) Hide(); else Show(); return; }
        base.WndProc(ref m);
    }

    // Paint and hit-test on the form itself. No focusable child buttons.
    sealed class Pill
    {
        public Rectangle Box;
        public string Label, Command;
    }
    void Add(int x, int y, int width, string label, string command)
    {
        pills.Add(new Pill { Box = new Rectangle(x,y,width,28), Label = label, Command = command });
    }
    void Row(int y, params string[] pairs)
    {
        int n = pairs.Length / 2;
        for (int i = 0; i < n; ++i)
        {
            int x = 14 + i * 342 / n;
            Add(x, y, 14 + (i+1)*342/n - x - 6, pairs[i*2], pairs[i*2+1]);
        }
    }
    void LayoutPanel()
    {
        Rectangle area = Screen.FromControl(this).WorkingArea;
        int w = mini ? 168 : 364, h = mini ? 44 : more ? 485 : 345;
        Bounds = new Rectangle(Math.Max(area.Left, Math.Min(Right, area.Right) - w),
            Math.Max(area.Top, Math.Min(Top, area.Bottom - h)), w, h);
        using (GraphicsPath path = Rounded(ClientRectangle, 16)) Region = new Region(path);
        pills.Clear();
        hover = pressed = null;
        if (mini) Add(83,8,74,"Expand","#mini");
        else
        {
            Add(166,8,56,"Mini","#mini");
            Add(228,8,58,"Hide","#hide");
            Add(292,8,58,"Quit","#quit");
            Row(70, "Buddy","buddy"+Duration, "Fight","fight"+Duration, "Duel · 1v1","duel"+Duration, "Nemesis","nemesis on");
            Row(105, "Brain","brain"+Duration, "Guard","stay"+Duration, "Call Buddy","start buddy");
            Add(128,142,70,"Auto","ff auto");
            Add(204,142,70,"On","ff on");
            Add(280,142,70,"Off","ff off");
            Add(86,179,98,"Random Foe","#random");
            Add(190,179,77,"Wave ×3","#wave");
            Add(273,179,77,"Spawn ▾","#spawn");
            Row(216, "Spawn Twin","twin\nstart", "Stop","stop", "Re-copy","recopy");
            Row(251, more ? "Style & more  ▴" : "Style & more  ▾", "#drawer");
            if (more)
            {
                Row(286, "Twins","twin", "Yiga","outfit yiga", "Wild","outfit wild", "Random","outfit random");
                Row(321, "Outfits ▾","#outfits", "Emotes ▾","#emotes");
                Row(356, "More moods ▾","#moods", "Poses & options ▾","#poses");
                Row(391, "Surf ▾","#surf", "Elemental VFX ▾","#elemental");
            }
        }
        Invalidate();
    }
    static GraphicsPath Rounded(Rectangle r, int radius)
    {
        int d = radius*2;
        GraphicsPath p = new GraphicsPath();
        p.AddArc(r.Left,r.Top,d,d,180,90);
        p.AddArc(r.Right-d,r.Top,d,d,270,90);
        p.AddArc(r.Right-d,r.Bottom-d,d,d,0,90);
        p.AddArc(r.Left,r.Bottom-d,d,d,90,90);
        p.CloseFigure();
        return p;
    }
    static void LabelText(Graphics g, string text, Font font, Color color, Rectangle box, TextFormatFlags align)
    {
        TextRenderer.DrawText(g, text, font, box, color, align | TextFormatFlags.VerticalCenter |
            TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding);
    }
    static string Cap(string s) { return s.Length == 0 ? "—" : Char.ToUpperInvariant(s[0]) + s.Substring(1); }
    string Mood { get { return nemesis ? "nemesis" : brain ? "brain" : mode; } }
    bool Selected(string command)
    {
        return command == Mood + Duration || (nemesis && command == "nemesis on") ||
            command == "ff " + fire || command == "sfx " + sound || (Mood == "stop" && command == "stop");
    }
    protected override void OnPaint(PaintEventArgs e)
    {
        Graphics g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        using (GraphicsPath border = Rounded(new Rectangle(0,0,Width-1,Height-1),16))
        using (Pen pen = new Pen(Color.FromArgb(71,78,88))) g.DrawPath(pen,border);
        using (Brush dot = new SolidBrush(freshness == "Live" ? Mint : freshness == "Stale" ? Orange : Muted))
            g.FillEllipse(dot,15,18,9,9);
        LabelText(g,"LONK",title,Color.White,new Rectangle(30,7,54,30),TextFormatFlags.Left);
        if (!mini)
        {
            LabelText(g,hotKey ? "Alt+L" : "Alt+L busy",small,hotKey ? Muted : Orange,new Rectangle(91,8,74,28),TextFormatFlags.Left);
            Rectangle badge = new Rectangle(14,41,97,22);
            using (GraphicsPath b = Rounded(badge,11))
            using (Brush fill = new SolidBrush(Color.FromArgb(37,62,58))) g.FillPath(fill,b);
            LabelText(g,Mood == "stay" ? "Guard" : Mood == "stop" ? "Off" : Cap(Mood),Font,Mint,badge,TextFormatFlags.HorizontalCenter);
            LabelText(g,"FF " + Cap(fire) + "   ·   SFX " + Cap(sound) + "   ·   " + freshness,small,
                freshness == "Stale" ? Orange : Muted,new Rectangle(116,41,234,22),TextFormatFlags.Right);
            LabelText(g,"FRIENDLY FIRE",small,Muted,new Rectangle(14,142,110,28),TextFormatFlags.Left);
            LabelText(g,"ENEMIES",small,Muted,new Rectangle(14,179,70,28),TextFormatFlags.Left);
            bool active = DateTime.UtcNow < toastUntil;
            string[] lines = active ? toast.Split('\n') : new string[] {previous,latest};
            for (int i = 0; i < lines.Length && i < 2; i++)
                LabelText(g,lines[i],small,active ? (warning ? Orange : Mint) : Muted,
                    new Rectangle(15,Height-53+i*20,334,20),TextFormatFlags.Left);
        }
        foreach (Pill p in pills)
        {
            bool selected = Selected(p.Command);
            using (GraphicsPath shape = Rounded(p.Box,14))
            using (Brush fill = new SolidBrush(selected ? Mint : p == hover ? Color.FromArgb(69,76,85) : Color.FromArgb(46,51,59)))
                g.FillPath(fill,shape);
            LabelText(g,p.Label,Font,selected ? Surface : Color.White,p.Box,TextFormatFlags.HorizontalCenter);
        }
    }
    Pill Hit(Point pt) { return pills.Find(delegate(Pill p) { return p.Box.Contains(pt); }); }
    protected override void OnMouseMove(MouseEventArgs e)
    {
        Pill p = Hit(e.Location);
        if (p != hover) { hover = p; Cursor = p == null ? Cursors.Default : Cursors.Hand; Invalidate(); }
    }
    protected override void OnMouseLeave(EventArgs e) { hover = null; Invalidate(); }
    protected override void OnMouseDown(MouseEventArgs e)
    {
        if (e.Button != MouseButtons.Left) return;
        pressed = Hit(e.Location);
        if (pressed != null) return;
        ReleaseCapture();
        SendMessage(Handle,0xA1,(IntPtr)2,IntPtr.Zero);
    }
    protected override void OnMouseUp(MouseEventArgs e)
    {
        Pill p = pressed;
        pressed = null;
        if (e.Button != MouseButtons.Left || p == null || p != Hit(e.Location)) return;
        switch (p.Command)
        {
            case "#quit": Close(); break;
            case "#hide": if (hotKey) Hide(); else WindowState = FormWindowState.Minimized; break;
            case "#mini": mini = !mini; LayoutPanel(); break;
            case "#drawer": more = !more; LayoutPanel(); break;
            case "#random": RandomFoes(1); break;
            case "#wave": RandomFoes(3); break;
            default: if (p.Command[0] == '#') MenuFor(p); else Send(p.Command); break;
        }
    }
    const string Outfits = "hylian wild zora desert snowquill flamebreaker stealth climbing radiant soldier rubber barbarian royal glide froggy miner ember charged frostbite mystic zonaite awakening depths yiga";
    const string Emotes = "look lookup eat meal yuck jump sulk surprise";
    const string Moods = "stalk block behind wander gift hide race spar flee party";
    const string Poses = "swim fastswim tread climb cling glide swing off";
    static readonly string[,] Enemies = {
        {"Red Bokoblin","Enemy_Bokoblin_Junior"},
        {"Blue Bokoblin","Enemy_Bokoblin_Middle"},
        {"Black Bokoblin","Enemy_Bokoblin_Senior"},
        {"Silver Bokoblin","Enemy_Bokoblin_Dark"},
        {"Moblin","Enemy_Moriblin_Junior"},
        {"Lizalfos","Enemy_Lizalfos_Junior"},
        {"Soldier Construct I","Enemy_Zonau_Robot_Junior"},
        {"Yiga Footsoldier","Enemy_Assassin_Junior"},
        {"Yiga Blademaster","Enemy_Assassin_Middle"},
        {"Aerocuda","Enemy_Toby_Junior"},
        {"Keese","Enemy_Keese"},
        {"Boss Bokoblin","Enemy_Bokoblin_Boss_Junior"},
        {"Captain Construct I","Enemy_Zonau_Golem_Junior"},
        {"Red-Maned Lynel","Enemy_Lynel_Junior"},
        {"Blue-Maned Lynel","Enemy_Lynel_Middle"},
        {"White-Maned Lynel","Enemy_Lynel_Senior"},
        {"Silver Lynel","Enemy_Lynel_Dark"},
        {"Hinox","Enemy_Giant_Junior"},
        {"Stone Talus","Enemy_Golem_Junior"},
        {"Flux Construct I","Enemy_Zonau_BlockMaster_Junior"},
    };

    void Item(string label, string command)
    {
        ToolStripMenuItem item = new ToolStripMenuItem(label);
        item.Checked = Selected(command);
        item.Click += delegate { if (command == "#quit") Close(); else Send(command); };
        popup.Items.Add(item);
    }
    void EnemyGroup(string name, int first, int end, string offset)
    {
        if (first > 0) popup.Items.Add(new ToolStripSeparator());
        ToolStripMenuItem heading = new ToolStripMenuItem(name);
        heading.Enabled = false;
        popup.Items.Add(heading);
        for (int i = first; i < end; i++)
        {
            int index = i;
            popup.Items.Add(Enemies[i,0],null,delegate { Enqueue(new Spawn(index,offset)); });
        }
    }
    void MenuFor(Pill p)
    {
        if (popup != null) popup.Dispose();
        popup = new ContextMenuStrip();
        popup.RenderMode = ToolStripRenderMode.System;
        switch (p.Command)
        {
            case "#spawn":
                EnemyGroup("Skirmish",0,9,"10 0 0.5");
                EnemyGroup("Flying",9,11,"10 0 4.5");
                EnemyGroup("Bosses && Heavy",11,Enemies.GetLength(0),"14 0 0.5");
                break;
            case "#outfits":
                foreach (string x in Outfits.Split(' ')) Item(Cap(x),"outfit " + x);
                Item("Underwear","naked");
                break;
            case "#emotes":
                foreach (string x in Emotes.Split(' ')) Item(Cap(x),"emote " + x);
                Item("Hit him","hit");
                break;
            case "#moods":
                foreach (string x in Moods.Split(' ')) Item(Cap(x),x + Duration);
                break;
            case "#poses":
                foreach (string x in Poses.Split(' ')) Item("Pose · " + x,"pose " + x);
                popup.Items.Add(new ToolStripSeparator());
                Item("Nemesis off","nemesis off");
                Item("Nemesis status","nemesis status");
                Item("Friendly fire status","ff status");
                Item("SFX on","sfx on");
                Item("SFX off","sfx off");
                Item("SFX status","sfx status");
                Item("VFX status","vfx");
                Item("Disable Buddy","nobuddy");
                Item("Allow Buddy","buddyok");
                Item("Disable Stalk","nostalk");
                Item("Allow Stalk","stalkok");
                Item("Quit HUD","#quit");
                break;
            case "#surf": Item("Run","surf run"); Item("Off","surf off"); break;
            case "#elemental": Item("On","vfx elemental on"); Item("Off","vfx elemental off"); break;
        }
        popup.Show(this,new Point(p.Box.Left,p.Box.Bottom));
    }

    void Toast(string text, bool failed)
    {
        toast = text;
        warning = failed;
        toastUntil = DateTime.UtcNow.AddSeconds(2.5);
        Invalidate();
    }
    bool Append(string text)
    {
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(commands)));
            byte[] bytes = Utf8.GetBytes(text + "\n");
            using (FileStream file = new FileStream(commands, FileMode.Append, FileAccess.Write, FileShare.ReadWrite | FileShare.Delete))
                file.Write(bytes,0,bytes.Length);
            return true;
        }
        catch (Exception ex)
        {
            Toast("Could not write commands\n" + ex.Message,true);
            return false;
        }
    }
    void SetMood(string next)
    {
        mode = next;
        brain = next == "brain";
        nemesis = next == "nemesis";
    }
    void Send(string command)
    {
        string lines = "survey lonk " + command.Replace("\n","\nsurvey lonk ");
        if (!Append(lines)) return;
        if (command.EndsWith(Duration) || command == "stop") SetMood(command.Split(' ')[0]);
        if (command == "start buddy") SetMood("buddy");
        if (command == "twin\nstart") SetMood("brain");
        if (command == "nemesis on" || command == "nemesis off") nemesis = command == "nemesis on";
        if (command.StartsWith("ff ") && command != "ff status") fire = command.Substring(3);
        if (command == "sfx on" || command == "sfx off") sound = command.Substring(4);
        Toast("Sent  ·  " + lines,false);
    }

    sealed class Spawn
    {
        public readonly string Title, Actor, Line;
        public Spawn(int index, string offset)
        {
            Title = Enemies[index,0];
            Actor = Enemies[index,1];
            Line = "survey spawn prop " + Actor + " " + offset;
        }
    }
    readonly Queue<Spawn> queue = new Queue<Spawn>();
    readonly Random random = new Random();
    bool pending, retry;
    int issues;
    DateTime deadline;
    string frame, preactor;
    void RandomFoes(int count)
    {
        string[] offsets = {"10 -2.5 0.5","12 0 0.5","10 2.5 0.5"};
        List<int> choices = new List<int>();
        for (int i = 0; i < 9; ++i) choices.Add(i);
        for (int i = 0; i < count; ++i)
        {
            int pick = random.Next(choices.Count);
            Enqueue(new Spawn(choices[pick],count == 1 ? "10 0 0.5" : offsets[i]));
            choices.RemoveAt(pick);
        }
    }
    void Enqueue(Spawn spawn)
    {
        bool first = queue.Count == 0;
        if (first) { ReadLog(); issues = 0; }
        queue.Enqueue(spawn);
        if (first) { Toast("Requested " + spawn.Title,false); Submit(); }
    }
    void Submit()
    {
        if (!retry) deadline = DateTime.UtcNow.AddSeconds(freshness == "Live" ? 12 : .9);
        retry = false;
        pending = true;
        if (!Append(queue.Peek().Line)) Advance("Could not send",true);
    }
    void Advance(string result, bool failed)
    {
        Spawn spawn = queue.Dequeue();
        pending = retry = false;
        frame = preactor = null;
        if (failed) ++issues;
        Toast(result + " · " + spawn.Title + (issues == 0 ? "" : "\n" + issues + " failed or unconfirmed"),issues > 0);
    }
    void Poll()
    {
        ReadLog();
        if (pending && DateTime.UtcNow >= deadline) Advance("Unconfirmed",true);
        if (queue.Count > 0 && (!pending || retry)) Submit();
        Invalidate();
    }
    static string Field(string[] words, string key)
    {
        foreach (string word in words)
            if (word.StartsWith(key,StringComparison.Ordinal)) return word.Substring(key.Length);
        return null;
    }
    static string Pointer(string[] words)
    {
        string value = Field(words,"preactor=");
        if (value == null || value == "(nil)") return null;
        if (value.StartsWith("0x",StringComparison.OrdinalIgnoreCase)) value = value.Substring(2);
        value = value.TrimStart('0');
        return value.Length == 0 ? null : value.ToLowerInvariant();
    }
    void SpawnReply(string result)
    {
        if (!pending) return;
        Spawn spawn = queue.Peek();
        string[] w = result.Split(' ');
        switch (w[0])
        {
            case "busy": if (frame == null) retry = true; return;
            case "spawn_call":
                if (frame != null || Field(w,"name=") != spawn.Actor) return;
                frame = Field(w,"frame=");
                retry = false;
                return;
            case "spawn_requested":
                if (frame == null || Field(w,"frame=") != frame || preactor != null) return;
                preactor = Pointer(w);
                if (Field(w,"ok=") == "1" && preactor != null) return;
                break;
            case "spawned":
            case "spawn_no_actor":
                if (preactor == null || Pointer(w) != preactor) return;
                if (w[0] == "spawned")
                {
                    if (Field(w,"name=") == spawn.Actor) Advance("Spawned",false);
                    return;
                }
                break;
            case "disabled": case "no_player": case "spawn_unavailable":
                if (frame != null) return;
                break;
            default: return;
        }
        Advance("Could not spawn",true);
    }

    // File identity distinguishes a rotated log from an append of the same size.
    [StructLayout(LayoutKind.Sequential)]
    struct FileInfoByHandle
    {
        public uint Attributes;
        public System.Runtime.InteropServices.ComTypes.FILETIME Created, Accessed, Written;
        public uint Volume, SizeHigh, SizeLow, Links, IndexHigh, IndexLow;
    }
    [DllImport("kernel32.dll")]
    static extern bool GetFileInformationByHandle(Microsoft.Win32.SafeHandles.SafeFileHandle file, out FileInfoByHandle info);
    long offset;
    DateTime lastWrite;
    ulong? identity;
    readonly byte[] chunk = new byte[65536];
    bool discardLine;
    readonly MemoryStream partialLine = new MemoryStream();
    void ResetLog()
    {
        discardLine = false;
        identity = null;
        offset = 0;
        partialLine.SetLength(0);
        SetMood("");
        fire = sound = "—";
        previous = latest = "";
    }
    void ReadLog()
    {
        try
        {
            using (FileStream file = new FileStream(log,FileMode.Open,FileAccess.Read,FileShare.ReadWrite | FileShare.Delete))
            {
                FileInfoByHandle info;
                if (!GetFileInformationByHandle(file.SafeFileHandle,out info)) throw new IOException();
                ulong id = ((ulong)info.IndexHigh << 32) | info.IndexLow;
                long end = file.Length;
                if (identity != id || end < offset)
                {
                    ResetLog();
                    identity = id;
                    offset = Math.Max(0,end-16384);
                    lastWrite = File.GetLastWriteTimeUtc(log);
                }
                else if (end > offset) lastWrite = DateTime.UtcNow;
                freshness = end == 0 ? "Offline" : lastWrite > DateTime.UtcNow.AddSeconds(-8) ? "Live" : "Stale";
                file.Position = offset;
                while (offset < end)
                {
                    int n = file.Read(chunk,0,(int)Math.Min(chunk.Length,end-offset));
                    if (n == 0) break;
                    ConsumeChunk(n);
                    offset += n;
                }
            }
        }
        catch (FileNotFoundException) { ResetLog(); freshness = "Offline"; }
        catch (DirectoryNotFoundException) { ResetLog(); freshness = "Offline"; }
        catch (IOException) { freshness = "Offline"; }
        catch (UnauthorizedAccessException) { freshness = "Offline"; }
    }
    void ConsumeChunk(int n)
    {
        int start = 0;
        for (int i = 0; i < n; i++)
        {
            if (chunk[i] != 10) continue;
            if (!discardLine && partialLine.Length + i - start <= 65536)
            {
                partialLine.Write(chunk,start,i-start);
                Consume(Utf8.GetString(partialLine.GetBuffer(),0,(int)partialLine.Length).TrimEnd('\r'));
            }
            discardLine = false;
            partialLine.SetLength(0);
            start = i+1;
        }
        // Ignore the entire oversized line, including any command-like suffix.
        if (partialLine.Length + n - start > 65536)
        {
            discardLine = true;
            partialLine.SetLength(0);
        }
        if (!discardLine) partialLine.Write(chunk,start,n-start);
    }
    void Consume(string line)
    {
        if (line.StartsWith("Lonk Full | "))
        {
            string[] fields = line.Split('|');
            if (fields.Length >= 4)
            {
                string value = fields[2].Trim().ToLowerInvariant();
                SetMood(value.Contains(" stay") ? "stay" : value.Split(' ')[0]);
                string[] settings = line.Split(' ');
                fire = Field(settings,"ff=") ?? fire;
                sound = Field(settings,"sfx=") ?? sound;
            }
            return;
        }
        if (!line.StartsWith("[survey] ")) return;
        string message = line.Substring(9);
        const string prop = "tag=prop status=";
        if (message.StartsWith(prop)) { SpawnReply(message.Substring(prop.Length)); return; }
        if (!message.StartsWith("lonk: ") && !message.StartsWith("trace: f=") &&
            !message.StartsWith("medic: ") && !message.StartsWith("twins: ") && !message.StartsWith("surf ")) return;
        string[] w = message.Split(' ');
        if (message.StartsWith("lonk: frame=") || message.StartsWith("trace: f=") || message.StartsWith("lonk: -> "))
        {
            string enabled = Field(w,"brain=");
            if (enabled != null) brain = enabled == "1";
            if (w.Length >= 3) mode = w[2];
            return;
        }
        if (message.StartsWith("lonk: friendly fire "))
            fire = message.Contains("(auto in duel)") ? "auto" : message.Contains("fire on") ? "on" : "off";
        else if (message.StartsWith("lonk: sfx ") && w.Length >= 3) sound = w[2];
        else if (message.StartsWith("lonk: nemesis: ")) nemesis = message.StartsWith("lonk: nemesis: on");
        else if (message.StartsWith("lonk: rival: hide ") || message.StartsWith("lonk: rival: peek ")) nemesis = true;
        else if (message == "lonk: rival: end") nemesis = false;
        else if (message.StartsWith("lonk: starting: body + ") || message.StartsWith("lonk: already here, now: ")) SetMood(w[w.Length-1]);
        else if (message == "lonk: stopped" || message == "lonk: done") SetMood("stop");
        else if (message.StartsWith("lonk: rival: unavailable") || message.StartsWith("lonk: start rejected")) SetMood("");
        else if (w.Length >= 5 && w[2] == "for" && w[4] == "frames,") SetMood(w[3] == "0" ? "stop" : w[1]);
        previous = latest;
        latest = message;
    }
}
