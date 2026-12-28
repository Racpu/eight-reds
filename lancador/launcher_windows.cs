// Janela do launcher para Windows: escolhe a ROM, confirma-a, corre construir_windows.sh no MSYS2 e abre o jogo.
// E aberta por "Eight Reds Launcher.bat". Quem a compila e o proprio Windows, que so conhece C# 5: nada de $"", ?. ou =>
// nas propriedades. O trabalho esta todo em construir_windows.sh, que diz o que esta a fazer com linhas que comecam por "== " ou @.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace EightReds {

// Um programa e tudo o que ele abrir. Ao cancelar, ou se o launcher fechar, param todos.
class Job {
    [StructLayout(LayoutKind.Sequential)]
    struct BasicLimits {
        public long PerProcessUserTimeLimit, PerJobUserTimeLimit;
        public uint LimitFlags;
        public UIntPtr MinimumWorkingSetSize, MaximumWorkingSetSize;
        public uint ActiveProcessLimit;
        public UIntPtr Affinity;
        public uint PriorityClass, SchedulingClass;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct ExtendedLimits {
        public BasicLimits Basic;
        public ulong ReadOperations, WriteOperations, OtherOperations, ReadBytes, WriteBytes, OtherBytes;
        public UIntPtr ProcessMemoryLimit, JobMemoryLimit, PeakProcessMemoryUsed, PeakJobMemoryUsed;
    }

    const int ExtendedLimitInformation = 9;
    const uint KillOnJobClose = 0x2000;

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr CreateJobObject(IntPtr security, string name);
    [DllImport("kernel32.dll")]
    static extern bool SetInformationJobObject(IntPtr job, int kind, ref ExtendedLimits info, int size);
    [DllImport("kernel32.dll")]
    static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32.dll")]
    static extern bool TerminateJobObject(IntPtr job, uint exitCode);
    [DllImport("kernel32.dll")]
    static extern bool CloseHandle(IntPtr handle);

    IntPtr handle;

    public Job(Process process) {
        handle = CreateJobObject(IntPtr.Zero, null);
        ExtendedLimits limits = new ExtendedLimits();
        limits.Basic.LimitFlags = KillOnJobClose;
        SetInformationJobObject(handle, ExtendedLimitInformation, ref limits, Marshal.SizeOf(typeof(ExtendedLimits)));
        AssignProcessToJobObject(handle, process.Handle);
    }

    public void Kill() {
        if (handle == IntPtr.Zero) return;
        TerminateJobObject(handle, 1);
        CloseHandle(handle);
        handle = IntPtr.Zero;
    }
}

public class Launcher : Form {
    const int RomSize = 8 * 1024 * 1024;
    const string RomSha1 = "9bef1128717f958171a4afac3ed78ee2bb4e86ce"; // Versao US, .z64
    const string Msys2Site = "https://www.msys2.org";

    [DllImport("user32.dll")]
    static extern bool SetProcessDPIAware();
    [DllImport("kernel32.dll")]
    static extern uint SetThreadExecutionState(uint flags);

    static readonly Color Soft = Color.FromArgb(96, 96, 96);
    static readonly Color Good = Color.FromArgb(16, 124, 16);
    static readonly Color Bad = Color.FromArgb(196, 43, 28);

    readonly string folder, logPath;
    readonly float scale;
    Label romLabel, status;
    CheckBox textures, models, cleanUp;
    Button chooseButton, mainButton, playButton, logButton;
    ProgressBar progress;

    string rom, error, warning;
    Process process;
    Job job;
    StreamWriter log;
    Action<int> whenDone;
    readonly Queue<string> lines = new Queue<string>(); // Escrita por outras threads
    readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();
    int quietTicks;
    bool cancelled, canCancel = true;

    public static void Run() {
        bool first;
        using (Mutex mutex = new Mutex(true, "Eight Reds Launcher", out first)) {
            if (!first) {
                MessageBox.Show("O launcher já está aberto.", "Eight Reds Launcher");
                return;
            }
            SetProcessDPIAware();
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new Launcher(Environment.GetEnvironmentVariable("ER_PASTA"), Environment.GetEnvironmentVariable("ER_ROM")));
        }
    }

    // --- Janela

    int Px(int size) {
        return (int) Math.Round(size * scale);
    }

    Label NewLabel(string text, float size, FontStyle style, Color color, int top) {
        Label l = new Label();
        l.Text = text;
        l.Font = new Font("Segoe UI", size, style);
        l.ForeColor = color;
        l.AutoSize = true;
        l.UseMnemonic = false;
        l.MaximumSize = new Size(Px(560), 0);
        l.Margin = new Padding(0, Px(top), 0, 0);
        return l;
    }

    CheckBox Option(string text) {
        CheckBox c = new CheckBox();
        c.Text = text;
        c.Checked = true;
        c.AutoSize = true;
        c.Margin = new Padding(Px(2), Px(6), 0, 0);
        return c;
    }

    Button NewButton(string text, EventHandler action) {
        Button b = new Button();
        b.Text = text;
        b.AutoSize = true;
        b.Padding = new Padding(Px(8), Px(2), Px(8), Px(2));
        b.Margin = new Padding(0, 0, Px(8), 0);
        b.UseVisualStyleBackColor = true;
        b.Click += action;
        return b;
    }

    FlowLayoutPanel Row(int top, params Control[] controls) {
        FlowLayoutPanel p = new FlowLayoutPanel();
        p.AutoSize = true;
        p.AutoSizeMode = AutoSizeMode.GrowAndShrink;
        p.WrapContents = false;
        p.Margin = new Padding(0, Px(top), 0, 0);
        p.Controls.AddRange(controls);
        return p;
    }

    Launcher(string projectFolder, string firstRom) {
        folder = projectFolder;
        logPath = Path.Combine(Path.GetTempPath(), "Eight Reds Launcher.log");
        using (Graphics g = Graphics.FromHwnd(IntPtr.Zero)) scale = g.DpiX / 96f;

        AutoScaleMode = AutoScaleMode.None; // As medidas ja passam todas por Px
        Text = "Eight Reds Launcher";
        Font = new Font("Segoe UI", 9.75f);
        BackColor = Color.White;
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        Icon = DrawIcon();
        AllowDrop = true;
        AutoSize = true;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;

        chooseButton = NewButton("Escolher ROM…", delegate { ChooseRom(); });
        romLabel = NewLabel("Nenhuma ROM escolhida. Também a podes arrastar para esta janela.", 9.75f, FontStyle.Regular, Soft, 6);
        romLabel.MaximumSize = new Size(Px(410), 0);
        textures = Option("Texturas realistas (440 MB, Poly Haven e SM64 Reloaded)");
        models = Option("Personagens em HD (64 MB, Render96)");
        cleanUp = Option("Apagar os ficheiros temporários no fim");
        progress = new ProgressBar();
        progress.Size = new Size(Px(560), Px(18));
        progress.Maximum = 1000;
        progress.MarqueeAnimationSpeed = 30;
        progress.Margin = new Padding(0, Px(8), 0, 0);
        status = NewLabel("", 9.75f, FontStyle.Regular, Color.Black, 8);
        status.AutoSize = false;
        status.Size = new Size(Px(560), Px(58));
        mainButton = NewButton("Compilar", delegate { MainAction(); });
        playButton = NewButton("Jogar", delegate { Play(); });
        logButton = NewButton("Ver registo", delegate { OpenText(logPath); });
        Button credits = NewButton("Créditos e licenças", delegate { OpenText(Path.Combine(folder, "CREDITOS.txt")); });

        FlowLayoutPanel all = new FlowLayoutPanel();
        all.FlowDirection = FlowDirection.TopDown;
        all.WrapContents = false;
        all.AutoSize = true;
        all.AutoSizeMode = AutoSizeMode.GrowAndShrink;
        all.Padding = new Padding(Px(24), Px(16), Px(24), Px(18));
        all.Controls.AddRange(new Control[] {
            NewLabel("Eight Reds Launcher", 18f, FontStyle.Bold, Color.Black, 0),
            NewLabel("Compila o jogo neste PC, a partir da tua cópia. Não traz a ROM nem nada tirado dela.", 9.75f, FontStyle.Regular, Soft, 4),
            NewLabel("1. A tua ROM", 11f, FontStyle.Bold, Color.Black, 18),
            NewLabel("Versão US, em .z64, .v64 ou .n64. Fica no teu PC e não é enviada para lado nenhum.", 9f, FontStyle.Regular, Soft, 4),
            Row(8, chooseButton, romLabel),
            NewLabel("2. O que instalar", 11f, FontStyle.Bold, Color.Black, 18),
            textures, models, cleanUp,
            NewLabel("As texturas e as personagens são descarregadas dos sítios dos autores. As do SM64 Reloaded e do Render96 não têm licença indicada: são só para uso pessoal.", 9f, FontStyle.Regular, Soft, 6),
            NewLabel("3. Compilar", 11f, FontStyle.Bold, Color.Black, 18),
            progress, status,
            Row(4, mainButton, playButton, logButton, credits),
            NewLabel("Projeto de fãs, gratuito. Não é afiliado, patrocinado nem aprovado pela Nintendo. Precisas de uma cópia legal do jogo original.", 8.25f, FontStyle.Regular, Soft, 16),
        });
        Controls.Add(all);

        DragEnter += delegate(object sender, DragEventArgs e) {
            e.Effect = !Busy && e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None;
        };
        DragDrop += delegate(object sender, DragEventArgs e) {
            string[] files = e.Data.GetData(DataFormats.FileDrop) as string[];
            if (files != null && files.Length > 0) UseRom(files[0]);
        };
        FormClosing += delegate(object sender, FormClosingEventArgs e) { e.Cancel = !ConfirmStop(); };
        Shown += delegate { Activate(); };
        timer.Interval = 100;
        timer.Tick += delegate { Poll(); };

        if (File.Exists(GamePath)) Say("O jogo já está compilado. Podes jogar ou compilar outra vez.", false);
        if (!string.IsNullOrEmpty(firstRom)) UseRom(firstRom);
        RefreshButtons();
    }

    // O mesmo cubo do launcher do Mac
    static Icon DrawIcon() {
        using (Bitmap b = new Bitmap(64, 64)) {
            using (Graphics g = Graphics.FromImage(b)) {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                using (GraphicsPath p = new GraphicsPath()) {
                    p.AddArc(2, 2, 24, 24, 180, 90);
                    p.AddArc(38, 2, 24, 24, 270, 90);
                    p.AddArc(38, 38, 24, 24, 0, 90);
                    p.AddArc(2, 38, 24, 24, 90, 90);
                    p.CloseFigure();
                    using (Brush back = new LinearGradientBrush(new Rectangle(0, 0, 64, 64), Color.FromArgb(61, 97, 158), Color.FromArgb(26, 41, 77), 90f)) g.FillPath(back, p);
                }
                Face(g, Color.FromArgb(250, 219, 133), 32, 13, 48, 22, 32, 31, 16, 22);
                Face(g, Color.FromArgb(235, 168, 71), 16, 24, 31, 33, 31, 51, 16, 42);
                Face(g, Color.FromArgb(189, 112, 46), 48, 24, 33, 33, 33, 51, 48, 42);
            }
            return Icon.FromHandle(b.GetHicon());
        }
    }

    static void Face(Graphics g, Color color, params int[] xy) {
        Point[] points = new Point[xy.Length / 2];
        for (int i = 0; i < points.Length; i++) points[i] = new Point(xy[2 * i], xy[2 * i + 1]);
        using (Brush brush = new SolidBrush(color)) g.FillPolygon(brush, points);
    }

    string GamePath {
        get { return Path.Combine(folder, "jogo", "Eight Reds.exe"); }
    }

    bool Busy {
        get { return process != null; }
    }

    void Say(string text, bool bad) {
        status.Text = text;
        status.ForeColor = bad ? Bad : Color.Black;
    }

    void RefreshButtons() {
        bool installed = File.Exists(GamePath);
        chooseButton.Enabled = textures.Enabled = models.Enabled = cleanUp.Enabled = !Busy;
        mainButton.Text = Busy ? "Cancelar" : installed ? "Compilar outra vez" : "Compilar";
        mainButton.Enabled = Busy ? canCancel && !cancelled : rom != null;
        playButton.Visible = installed;
        playButton.Enabled = !Busy;
        logButton.Visible = File.Exists(logPath);
        AcceptButton = Busy ? null : installed ? playButton : mainButton;
    }

    // value: 0 a 1, ou menos de 0 se nao se sabe quanto falta
    void ShowProgress(double value) {
        ProgressBarStyle style = value < 0 ? ProgressBarStyle.Marquee : ProgressBarStyle.Continuous;
        if (progress.Style != style) progress.Style = style;
        if (value >= 0) progress.Value = (int) (Math.Min(1, value) * progress.Maximum);
    }

    // --- ROM

    void ChooseRom() {
        using (OpenFileDialog d = new OpenFileDialog()) {
            d.Title = "Escolhe a tua ROM (versão US)";
            d.Filter = "ROM (*.z64;*.v64;*.n64;*.rom;*.bin)|*.z64;*.v64;*.n64;*.rom;*.bin|Todos os ficheiros|*.*";
            if (d.ShowDialog(this) == DialogResult.OK) UseRom(d.FileName);
        }
    }

    // As copias de cartuchos existem em tres ordens de bytes. Passa qualquer uma para a do .z64.
    static void ToZ64Order(byte[] b) {
        int swap = b[0] == 0x37 && b[1] == 0x80 ? 2 : b[0] == 0x40 && b[1] == 0x12 ? 4 : 0;
        for (int i = 0; swap != 0 && i < b.Length; i += swap) Array.Reverse(b, i, swap);
    }

    static bool IsRightRom(string path) {
        // Um ficheiro enorme escolhido por engano nem chega a ser lido
        if (!File.Exists(path) || new FileInfo(path).Length != RomSize) return false;
        byte[] data = File.ReadAllBytes(path);
        ToZ64Order(data);
        using (SHA1 sha = SHA1.Create()) {
            return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "").ToLowerInvariant() == RomSha1;
        }
    }

    void UseRom(string path) {
        if (Busy) return;
        string name = Path.GetFileName(path);
        bool good;
        try {
            good = IsRightRom(path);
        } catch (Exception e) {
            rom = null;
            romLabel.Text = "Não foi possível ler " + name + ": " + e.Message;
            romLabel.ForeColor = Bad;
            RefreshButtons();
            return;
        }
        rom = good ? path : null;
        romLabel.Text = good ? "✓ " + name + " é a versão US certa." : "✗ " + name + " não é a versão US original (o código SHA-1 não corresponde).";
        romLabel.ForeColor = good ? Good : Bad;
        if (!good) Say("", false);
        else if (!File.Exists(GamePath)) Say("Tudo pronto para compilar.", false);
        RefreshButtons();
    }

    // --- Compilar

    static bool IsMsys2(string path) {
        return !string.IsNullOrEmpty(path) && File.Exists(Path.Combine(path, @"usr\bin\bash.exe"));
    }

    static string FindMsys2() {
        string chosen = Environment.GetEnvironmentVariable("MSYS2");
        if (IsMsys2(chosen)) return chosen;
        if (IsMsys2(@"C:\msys64")) return @"C:\msys64";
        // Noutra pasta: o Windows sabe onde cada programa ficou instalado
        foreach (RegistryKey root in new RegistryKey[] { Registry.CurrentUser, Registry.LocalMachine }) {
            using (RegistryKey list = root.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Uninstall")) {
                if (list == null) continue;
                foreach (string name in list.GetSubKeyNames()) {
                    using (RegistryKey program = list.OpenSubKey(name)) {
                        if (program == null) continue;
                        string title = program.GetValue("DisplayName") as string, path = program.GetValue("InstallLocation") as string;
                        if (title != null && title.StartsWith("MSYS2") && IsMsys2(path)) return path;
                    }
                }
            }
        }
        return null;
    }

    void MainAction() {
        if (Busy) {
            Cancel();
            return;
        }
        if (rom == null) return;
        string msys2 = FindMsys2();
        if (msys2 != null) {
            Build(msys2);
            return;
        }
        DialogResult answer = MessageBox.Show(this,
            "Falta o MSYS2, o programa gratuito que traz as ferramentas para compilar.\n\n" +
            "Sim: instala-o agora com o winget, do Windows, e aceita as condições do winget e do MSYS2.\n" +
            "Não: abre " + Msys2Site + ", para o instalares tu na pasta proposta.",
            "Eight Reds Launcher", MessageBoxButtons.YesNoCancel, MessageBoxIcon.Information);
        if (answer == DialogResult.Yes) InstallMsys2();
        else if (answer == DialogResult.No) OpenMsys2Site("Instala o MSYS2 e depois carrega outra vez em \"Compilar\".", false);
    }

    void OpenMsys2Site(string text, bool bad) {
        Say(text, bad);
        try {
            Process.Start(Msys2Site);
        } catch (Exception) {
            Say("Abre " + Msys2Site + " no navegador, instala o MSYS2 e tenta outra vez.", true);
        }
    }

    void InstallMsys2() {
        ProcessStartInfo info = new ProcessStartInfo("winget.exe",
            "install --id MSYS2.MSYS2 --exact --source winget --accept-package-agreements --accept-source-agreements --disable-interactivity");
        // Interromper uma instalacao deixava-a a meio
        if (!Start(info, false, delegate(int code) {
            string msys2 = FindMsys2();
            if (msys2 != null) Build(msys2);
            else OpenMsys2Site("O winget não conseguiu instalar o MSYS2. Instala-o a partir do sítio que abriu e tenta outra vez.", true);
        })) {
            OpenMsys2Site("Este Windows não tem o winget. Instala o MSYS2 a partir do sítio que abriu e tenta outra vez.", true);
            return;
        }
        ShowProgress(-1);
        Say("A instalar o MSYS2…", false);
    }

    void Build(string msys2) {
        StringBuilder arguments = new StringBuilder("-l \"" + Path.Combine(folder, "lancador", "construir_windows.sh") + "\"");
        if (!textures.Checked) arguments.Append(" --sem-texturas");
        if (!models.Checked) arguments.Append(" --sem-modelos");
        if (!cleanUp.Checked) arguments.Append(" --guardar");
        ProcessStartInfo info = new ProcessStartInfo(Path.Combine(msys2, @"usr\bin\bash.exe"), arguments.ToString());
        info.EnvironmentVariables["MSYSTEM"] = "UCRT64";
        info.EnvironmentVariables["ER_LANCADOR"] = "1";
        info.EnvironmentVariables["ER_ROM"] = rom;
        if (!Start(info, true, BuildDone)) {
            Say("Não foi possível começar: " + error, true);
            return;
        }
        ShowProgress(-1);
        Say("A começar…", false);
    }

    bool Start(ProcessStartInfo info, bool cancellable, Action<int> done) {
        info.UseShellExecute = false;
        info.CreateNoWindow = true;
        info.RedirectStandardOutput = info.RedirectStandardError = true;
        info.StandardOutputEncoding = info.StandardErrorEncoding = Encoding.UTF8;
        error = warning = null;
        cancelled = false;
        canCancel = cancellable;
        quietTicks = 0;
        lines.Clear();
        Process p = new Process();
        p.StartInfo = info;
        DataReceivedEventHandler received = delegate(object sender, DataReceivedEventArgs e) {
            if (e.Data == null) return;
            lock (lines) lines.Enqueue(e.Data);
        };
        p.OutputDataReceived += received;
        p.ErrorDataReceived += received;
        try {
            log = new StreamWriter(logPath, false, new UTF8Encoding(true));
            p.Start();
        } catch (Exception e) {
            error = e.Message;
            if (log != null) log.Close();
            log = null;
            p.Dispose();
            return false;
        }
        if (cancellable) job = new Job(p);
        p.BeginOutputReadLine();
        p.BeginErrorReadLine();
        process = p;
        whenDone = done;
        SetThreadExecutionState(0x80000001); // Nao adormecer enquanto compila
        timer.Start();
        RefreshButtons();
        return true;
    }

    void Poll() {
        List<string> news = new List<string>();
        lock (lines) {
            while (lines.Count > 0) news.Add(lines.Dequeue());
        }
        foreach (string line in news) Received(line);
        if (process == null || !process.HasExited) return;
        // O que o programa escreveu por ultimo ainda pode vir a caminho
        quietTicks = news.Count > 0 ? 0 : quietTicks + 1;
        if (quietTicks < 8) return;

        timer.Stop();
        int code = process.ExitCode;
        if (job != null) job.Kill(); // O MSYS2 deixa as vezes programas abertos
        job = null;
        process.Dispose();
        process = null;
        log.Close();
        log = null;
        SetThreadExecutionState(0x80000000);
        ShowProgress(0);
        Action<int> done = whenDone;
        done(code);
        RefreshButtons();
    }

    void Received(string line) {
        line = line.TrimEnd('\r');
        if (line.StartsWith("@parte ")) { // Sao muitas, e nao interessam no registo
            double value;
            if (!cancelled && double.TryParse(line.Substring(7), NumberStyles.Float, CultureInfo.InvariantCulture, out value)) ShowProgress(value);
            return;
        }
        log.WriteLine(line);
        if (line.StartsWith("@cancelar ")) {
            canCancel = line.EndsWith("1");
            RefreshButtons();
        } else if (line.StartsWith("[ERRO] ")) {
            error = line.Substring(7);
        } else if (line.StartsWith("[AVISO] ")) {
            warning = line.Substring(8);
        } else if (!cancelled && line.StartsWith("== ")) {
            ShowProgress(-1);
            Say(line.Substring(3) + "…", false);
        } else if (!cancelled && line.StartsWith("@passo ")) {
            Say(line.Substring(7) + "…", false);
        }
    }

    void BuildDone(int code) {
        if (cancelled) {
            Say("Cancelado. O que já foi descarregado fica guardado para a próxima vez.", false);
        } else if (code == 0) {
            ShowProgress(1);
            if (warning != null) Say(warning, true);
            else Say("Pronto. O jogo está na pasta \"jogo\". Tem dados da tua ROM: é só para ti, não o partilhes.", false);
            Activate();
        } else {
            Say(error != null ? error : "Algo correu mal. Vê o registo.", true);
        }
    }

    void Cancel() {
        if (!canCancel || job == null) return;
        cancelled = true;
        Say("A cancelar…", false);
        job.Kill();
        RefreshButtons();
    }

    bool ConfirmStop() {
        if (!Busy) return true;
        if (!canCancel) {
            MessageBox.Show(this, "Espera que a instalação das ferramentas acabe. Interrompê-la podia estragá-la.", "Eight Reds Launcher");
            return false;
        }
        if (MessageBox.Show(this, "Parar a compilação? O que já foi descarregado fica guardado para a próxima vez.", "Eight Reds Launcher",
                            MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return false;
        if (Busy && !canCancel) return false; // Pode ter mudado com a pergunta aberta
        if (job != null) job.Kill();
        return true;
    }

    // --- Resto

    void Play() {
        ProcessStartInfo info = new ProcessStartInfo(GamePath);
        info.WorkingDirectory = Path.GetDirectoryName(GamePath);
        try {
            Process.Start(info);
        } catch (Exception e) {
            Say("Não foi possível abrir o jogo: " + e.Message, true);
        }
    }

    void OpenText(string path) {
        try {
            Process.Start("notepad.exe", "\"" + path + "\"");
        } catch (Exception e) {
            Say(e.Message, true);
        }
    }
}

}
