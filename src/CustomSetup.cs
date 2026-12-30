using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

[assembly: AssemblyTitle("SecureVault 自定义安装")]
[assembly: AssemblyVersion("2.1.1.0")]

internal sealed class CustomSetup : Form {
    readonly TextBox path = new TextBox();
    readonly Label error = new Label();
    readonly Button next = new Button();
    int result = 2;

    public CustomSetup() {
        Text = "SecureVault  ·  自定义安装";
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        Font = new Font("Microsoft YaHei UI", 10);
        AutoScaleMode = AutoScaleMode.Dpi;
        AutoScaleDimensions = new SizeF(96, 96);
        StartPosition = FormStartPosition.CenterScreen;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = MinimizeBox = false;
        BackColor = Color.White;
        ForeColor = Color.FromArgb(20, 35, 55);
        ClientSize = new Size(570, 268);
        var title = new Label {Text = "选择安装位置", Font = new Font(Font.FontFamily, 16, FontStyle.Bold)};
        title.SetBounds(26, 19, 510, 39);
        var note = new Label { Text = "可输入完整路径或浏览文件夹。请将个人保险箱保存在其他目录。" };
        note.SetBounds(28, 66, 520, 27);
        path.Text = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                 "Programs", "SecureVault Desktop");
        path.SetBounds(30, 109, 413, 30);
        var browse = new Button { Text = "浏览…" };
        browse.SetBounds(453, 104, 87, 35);
        browse.Click += delegate {
            using (var picker = new FolderBrowserDialog()) {
                picker.Description = "选择 SecureVault 的安装目录";
                if (Directory.Exists(path.Text)) picker.SelectedPath = path.Text;
                if (picker.ShowDialog(this) == DialogResult.OK) {
                    string folder = picker.SelectedPath;
                    path.Text = Path.GetFileName(folder).StartsWith("SecureVault", StringComparison.OrdinalIgnoreCase)
                        ? folder : Path.Combine(folder, "SecureVault Desktop");
                }
            }
        };
        error.ForeColor = Color.FromArgb(170, 38, 54);
        error.SetBounds(28, 146, 514, 53);
        path.TextChanged += delegate { error.Text = ""; };
        var cancel = new Button { Text = "取消", DialogResult = DialogResult.Cancel };
        cancel.SetBounds(311, 205, 90, 38);
        next.Text = "继续安装";
        next.BackColor = Color.FromArgb(0, 123, 114);
        next.ForeColor = Color.White;
        next.FlatStyle = FlatStyle.Flat;
        next.SetBounds(412, 205, 128, 38);
        next.Click += Install;
        Controls.AddRange(new Control[] {path, browse, next, cancel, title, note, error});
        AcceptButton = next;
        CancelButton = cancel;
    }

    [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet=System.Runtime.InteropServices.CharSet.Unicode)]
    static extern bool CreateDirectory(string path, IntPtr security);

    static string Destination(string input) {
        string dir = input.Trim().Trim('"').Replace('/', '\\');
        if (dir.Length < 3 || dir[1] != ':' || dir[2] != '\\' ||
            dir.IndexOfAny(Path.GetInvalidPathChars()) >= 0 || dir.Substring(2).IndexOfAny(new[]{'*','?',':'}) >= 0)
            throw new IOException(@"请输入本地完整路径，例如 D:\Apps\SecureVault。");
        dir = Path.GetFullPath(dir).TrimEnd('\\');
        if (dir.Length <= 2 || File.Exists(dir) || new DriveInfo(dir.Substring(0, 3)).DriveType == DriveType.Network)
            throw new IOException("请选择专用的程序文件夹，不能使用盘符根目录、文件或保险箱。");
        for (var node = new DirectoryInfo(dir); node != null; node = node.Parent) {
            if (node.Exists && ((node.Attributes & FileAttributes.ReparsePoint) != 0 ||
                File.Exists(Path.Combine(node.FullName, "vault.meta"))))
                throw new IOException("不能安装到保险箱、其子目录或链接目录中。");
        }
        return dir;
    }

    void Install(object sender, EventArgs args) {
        string work = null, setup = null;
        try {
            string dir = Destination(path.Text);
            path.Text = dir;
            // 优先使用本地用户目录，受限时回退到所选位置的现有父目录。
            var parent = Directory.GetParent(dir);
            while (parent != null && !parent.Exists) parent = parent.Parent;
            if (parent == null) throw new IOException("找不到所选磁盘，请选择可用的盘符。");
            string tag = "sv-" + Guid.NewGuid().ToString("N");
            foreach (var location in new[]{Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), parent.FullName}) {
                if (String.IsNullOrEmpty(location)) continue;
                var candidate = Path.Combine(location, tag);
                if (!CreateDirectory(candidate, IntPtr.Zero)) continue;
                work = candidate;
                break;
            }
            if (work == null) throw new IOException("无法创建安装临时目录，请选择可写的文件夹。");
            string target = Path.Combine(work, Path.GetFileName(Application.ExecutablePath));
            using (var src = Assembly.GetExecutingAssembly().GetManifestResourceStream("Setup.exe"))
            using (var dst = new FileStream(target, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                setup = target;
                src.CopyTo(dst);
            }
            var start = new ProcessStartInfo(setup, "/DIR=\"" + dir + "\"") {
                WorkingDirectory = work, UseShellExecute = false
            };
            start.EnvironmentVariables["TEMP"] = work;
            start.EnvironmentVariables["TMP"] = work;
            Hide();
            using (var child = Process.Start(start)) {
                child.WaitForExit();
                result = child.ExitCode;
            }
            if (result == 0 || result == 2) { Close(); return; }
            throw new IOException("安装未完成，请检查所选目录的写入权限，或更换安装位置。");
        } catch (Exception ex) {
            error.Text = ex.Message;
            Show();
            path.Focus();
        } finally {
            // 仅清理本次释放的文件与空目录。
            try {
                if (setup != null) File.Delete(setup);
                if (work != null) Directory.Delete(work, false);
            } catch (IOException) {} catch (UnauthorizedAccessException) {}
        }
    }

    [STAThread]
    static int Main() {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        using (var form = new CustomSetup()) {
            Application.Run(form);
            return form.result;
        }
    }
}
