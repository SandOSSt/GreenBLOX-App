using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

namespace GreenBloxSetup
{
    internal static class Program
    {
        [STAThread]
        private static void Main(string[] args)
        {
            if (Array.Exists(args, argument =>
                String.Equals(argument, "--updated", StringComparison.OrdinalIgnoreCase)))
            {
                try
                {
                    RunSilentUpdate();
                }
                catch (Exception error)
                {
                    WriteUpdateLog(error.ToString());
                    Environment.ExitCode = 1;
                }
                return;
            }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new InstallerForm());
        }

        private static void RunSilentUpdate()
        {
            string installDirectory = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "Programs",
                "GreenBlox");
            string payloadPath = Path.Combine(
                Path.GetTempPath(), "GreenBlox-Update-" + Guid.NewGuid().ToString("N") + ".exe");

            try
            {
                DateTime deadline = DateTime.UtcNow.AddSeconds(120);
                while (DateTime.UtcNow < deadline)
                {
                    Process[] running = Process.GetProcessesByName("GreenBlox");
                    if (running.Length == 0) break;
                    for (int i = 0; i < running.Length; i++) running[i].Dispose();
                    System.Threading.Thread.Sleep(250);
                }
                Process[] remaining = Process.GetProcessesByName("GreenBlox");
                bool stillRunning = remaining.Length > 0;
                for (int i = 0; i < remaining.Length; i++) remaining[i].Dispose();
                if (stillRunning) throw new TimeoutException("GreenBlox did not close before update installation.");

                InstallerForm.ExtractPayload(payloadPath);
                ProcessStartInfo start = new ProcessStartInfo();
                start.FileName = payloadPath;
                start.Arguments = "/S";
                start.WorkingDirectory = Path.GetDirectoryName(payloadPath);
                start.UseShellExecute = false;
                start.CreateNoWindow = true;
                start.WindowStyle = ProcessWindowStyle.Hidden;
                using (Process installer = Process.Start(start))
                {
                    if (installer == null) throw new InvalidOperationException("Windows did not start the update installer.");
                    installer.WaitForExit();
                    if (installer.ExitCode != 0)
                    {
                        throw new InvalidOperationException("The update installer exited with code " + installer.ExitCode + ".");
                    }
                }

                string executable = Path.Combine(installDirectory, "GreenBlox.exe");
                if (!File.Exists(executable)) throw new FileNotFoundException("The updated GreenBlox app was not found.", executable);
                ProcessStartInfo launch = new ProcessStartInfo();
                launch.FileName = executable;
                launch.WorkingDirectory = installDirectory;
                launch.UseShellExecute = true;
                Process.Start(launch);
            }
            finally
            {
                if (File.Exists(payloadPath)) File.Delete(payloadPath);
            }
        }

        private static void WriteUpdateLog(string message)
        {
            try
            {
                string directory = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                    "GreenBlox");
                Directory.CreateDirectory(directory);
                File.AppendAllText(
                    Path.Combine(directory, "update.log"),
                    DateTime.UtcNow.ToString("o") + " " + message + Environment.NewLine);
            }
            catch (Exception logError)
            {
                Console.Error.WriteLine("Could not write update failure log: " + logError.Message);
            }
        }
    }

    internal sealed class InstallerForm : Form
    {
        private const string PayloadMagic = "GBXSET01";
        private const int FooterSize = 16;
        private readonly Label status;
        private readonly Label details;
        private readonly PictureBox logo;
        private readonly InstallerProgress progress;
        private readonly Button actionButton;
        private readonly Timer timer;
        private readonly string installDirectory;
        private string payloadPath;
        private Process installerProcess;
        private bool hadExistingInstall;
        private bool cancellationRequested;
        private bool closeAllowed;
        private bool completed;

        [DllImport("gdi32.dll", SetLastError = true)]
        private static extern IntPtr CreateRoundRectRgn(int left, int top, int right, int bottom, int width, int height);

        [DllImport("gdi32.dll")]
        private static extern bool DeleteObject(IntPtr handle);

        [DllImport("user32.dll", SetLastError = true)]
        private static extern int SetWindowRgn(IntPtr window, IntPtr region, bool redraw);

        [DllImport("user32.dll")]
        private static extern bool ReleaseCapture();

        [DllImport("user32.dll", CharSet = CharSet.Auto)]
        private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);

        public InstallerForm()
        {
            Text = "GreenBlox Setup";
            ClientSize = new Size(650, 440);
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Color.FromArgb(27, 27, 27);
            ForeColor = Color.White;
            ShowInTaskbar = true;
            DoubleBuffered = true;
            Font = new Font("Segoe UI", 10F, FontStyle.Regular, GraphicsUnit.Point);

            installDirectory = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "Programs",
                "GreenBlox");

            logo = new PictureBox();
            logo.BackColor = Color.Transparent;
            logo.Location = new Point(250, 38);
            logo.Size = new Size(150, 150);
            logo.SizeMode = PictureBoxSizeMode.Zoom;
            logo.Image = LoadLogo();

            status = new Label();
            status.AutoSize = false;
            status.BackColor = Color.Transparent;
            status.ForeColor = Color.FromArgb(245, 245, 245);
            status.Font = new Font("Segoe UI", 22F, FontStyle.Regular, GraphicsUnit.Point);
            status.Location = new Point(35, 213);
            status.Size = new Size(580, 40);
            status.Text = "Установка GreenBlox...";
            status.TextAlign = ContentAlignment.MiddleCenter;

            details = new Label();
            details.AutoSize = false;
            details.BackColor = Color.Transparent;
            details.ForeColor = Color.FromArgb(185, 185, 185);
            details.Font = new Font("Segoe UI", 10F, FontStyle.Regular, GraphicsUnit.Point);
            details.Location = new Point(35, 253);
            details.Size = new Size(580, 25);
            details.Text = "Подготовка установки";
            details.TextAlign = ContentAlignment.MiddleCenter;

            progress = new InstallerProgress();
            progress.Location = new Point(38, 304);
            progress.Size = new Size(574, 9);
            progress.Anchor = AnchorStyles.Left | AnchorStyles.Right;

            actionButton = new Button();
            actionButton.FlatStyle = FlatStyle.Flat;
            actionButton.FlatAppearance.BorderSize = 0;
            actionButton.BackColor = Color.FromArgb(85, 85, 85);
            actionButton.ForeColor = Color.White;
            actionButton.Font = new Font("Segoe UI", 16F, FontStyle.Regular, GraphicsUnit.Point);
            actionButton.Location = new Point(220, 350);
            actionButton.Size = new Size(210, 58);
            actionButton.Text = "Отмена";
            actionButton.UseVisualStyleBackColor = false;
            actionButton.Cursor = Cursors.Hand;
            actionButton.Click += ActionButtonClick;
            actionButton.MouseEnter += delegate { if (!completed) actionButton.BackColor = Color.FromArgb(105, 105, 105); };
            actionButton.MouseLeave += delegate { actionButton.BackColor = Color.FromArgb(85, 85, 85); };

            Controls.Add(logo);
            Controls.Add(status);
            Controls.Add(details);
            Controls.Add(progress);
            Controls.Add(actionButton);

            MouseDown += DragWindow;
            logo.MouseDown += DragWindow;
            status.MouseDown += DragWindow;
            details.MouseDown += DragWindow;

            timer = new Timer();
            timer.Interval = 80;
            timer.Tick += TimerTick;

            Resize += delegate { ApplyRoundedWindow(); };
            Shown += delegate { BeginInvoke((MethodInvoker)StartInstall); };
        }

        private static Image LoadLogo()
        {
            Stream stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("GreenBloxSetup.Logo.png");
            if (stream == null) throw new InvalidDataException("The monochrome GreenBlox logo resource is missing.");
            using (stream)
            using (Image source = Image.FromStream(stream))
            {
                return new Bitmap(source);
            }
        }

        private void ApplyRoundedWindow()
        {
            IntPtr region = CreateRoundRectRgn(0, 0, Width + 1, Height + 1, 26, 26);
            if (region == IntPtr.Zero) throw new InvalidOperationException("Could not create the rounded installer window.");
            if (SetWindowRgn(Handle, region, true) == 0)
            {
                DeleteObject(region);
                throw new InvalidOperationException("Could not apply rounded corners to the installer window.");
            }
        }

        private void DragWindow(object sender, MouseEventArgs e)
        {
            if (e.Button != MouseButtons.Left) return;
            ReleaseCapture();
            SendMessage(Handle, 0x00A1, new IntPtr(2), IntPtr.Zero);
        }

        private void StartInstall()
        {
            try
            {
                Process[] running = Process.GetProcessesByName("GreenBlox");
                if (running.Length > 0)
                {
                    for (int i = 0; i < running.Length; i++) running[i].Dispose();
                    SetFailure("Закройте GreenBlox и повторите установку.");
                    return;
                }
                for (int i = 0; i < running.Length; i++) running[i].Dispose();

                hadExistingInstall = Directory.Exists(installDirectory);
                payloadPath = Path.Combine(Path.GetTempPath(), "GreenBlox-Payload-" + Guid.NewGuid().ToString("N") + ".exe");
                ExtractPayload(payloadPath);

                ProcessStartInfo start = new ProcessStartInfo();
                start.FileName = payloadPath;
                start.Arguments = "/S";
                start.WorkingDirectory = Path.GetDirectoryName(payloadPath);
                start.UseShellExecute = false;
                start.CreateNoWindow = true;
                start.WindowStyle = ProcessWindowStyle.Hidden;
                installerProcess = Process.Start(start);
                if (installerProcess == null) throw new InvalidOperationException("Windows did not start the embedded installer.");

                details.Text = "Пожалуйста, подождите";
                timer.Start();
            }
            catch (Exception error)
            {
                SetFailure(error.Message);
                CleanupPayload();
            }
        }

        internal static void ExtractPayload(string outputPath)
        {
            string executable = Assembly.GetExecutingAssembly().Location;
            using (FileStream source = new FileStream(executable, FileMode.Open, FileAccess.Read, FileShare.Read))
            {
                if (source.Length < FooterSize) throw new InvalidDataException("The setup package is incomplete.");
                source.Seek(-FooterSize, SeekOrigin.End);
                byte[] footer = new byte[FooterSize];
                ReadExactly(source, footer, 0, footer.Length);
                string magic = Encoding.ASCII.GetString(footer, 0, 8);
                if (magic != PayloadMagic) throw new InvalidDataException("The setup package signature is invalid.");

                long payloadLength = BitConverter.ToInt64(footer, 8);
                long payloadOffset = source.Length - FooterSize - payloadLength;
                if (payloadLength <= 0 || payloadOffset <= 0) throw new InvalidDataException("The embedded installer payload is invalid.");

                source.Seek(payloadOffset, SeekOrigin.Begin);
                using (FileStream output = new FileStream(outputPath, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                {
                    byte[] buffer = new byte[1024 * 1024];
                    long remaining = payloadLength;
                    while (remaining > 0)
                    {
                        int count = source.Read(buffer, 0, (int)Math.Min(buffer.Length, remaining));
                        if (count <= 0) throw new EndOfStreamException("The embedded installer payload ended unexpectedly.");
                        output.Write(buffer, 0, count);
                        remaining -= count;
                    }
                    output.Flush();
                }
            }
        }

        private static void ReadExactly(Stream stream, byte[] buffer, int offset, int count)
        {
            while (count > 0)
            {
                int read = stream.Read(buffer, offset, count);
                if (read <= 0) throw new EndOfStreamException("The setup footer is incomplete.");
                offset += read;
                count -= read;
            }
        }

        private void TimerTick(object sender, EventArgs e)
        {
            progress.Advance();
            if (installerProcess == null) return;
            try
            {
                if (!installerProcess.HasExited) return;
                timer.Stop();
                int exitCode = installerProcess.ExitCode;
                installerProcess.Dispose();
                installerProcess = null;
                CleanupPayload();

                if (cancellationRequested)
                {
                    SetCancelled();
                }
                else if (exitCode == 0)
                {
                    SetComplete();
                }
                else
                {
                    if (!hadExistingInstall) CleanupPartialInstall();
                    SetFailure("Установка завершилась с кодом " + exitCode + ". Запустите установщик повторно.");
                }
            }
            catch (Exception error)
            {
                timer.Stop();
                SetFailure(error.Message);
            }
        }

        private void ActionButtonClick(object sender, EventArgs e)
        {
            if (completed)
            {
                LaunchGreenBlox();
                return;
            }
            if (installerProcess == null || installerProcess.HasExited)
            {
                closeAllowed = true;
                Close();
                return;
            }

            string warning = hadExistingInstall
                ? "Остановить обновление? При прерывании может потребоваться повторный запуск установщика."
                : "Остановить установку GreenBlox?";
            DialogResult answer = MessageBox.Show(this, warning, "GreenBlox Setup",
                MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2);
            if (answer != DialogResult.Yes) return;

            cancellationRequested = true;
            actionButton.Enabled = false;
            details.Text = "Остановка установки...";
            try
            {
                installerProcess.Kill();
            }
            catch (Exception error)
            {
                cancellationRequested = false;
                actionButton.Enabled = true;
                details.Text = error.Message;
            }
        }

        private void SetComplete()
        {
            completed = true;
            progress.SetComplete();
            status.Text = "GreenBlox установлен";
            details.Text = "Клиент готов к запуску";
            actionButton.Text = "Запустить";
            actionButton.Enabled = true;
            actionButton.BackColor = Color.FromArgb(85, 85, 85);
        }

        private void SetCancelled()
        {
            status.Text = "Установка отменена";
            details.Text = hadExistingInstall
                ? "Если клиент не запускается, повторите установку."
                : "Запустите установщик снова, чтобы продолжить.";
            actionButton.Text = "Закрыть";
            actionButton.Enabled = true;
            closeAllowed = true;
        }

        private void SetFailure(string message)
        {
            bool processRunning = false;
            if (installerProcess != null)
            {
                try
                {
                    processRunning = !installerProcess.HasExited;
                }
                catch (InvalidOperationException)
                {
                    processRunning = true;
                }
            }
            timer.Stop();
            if (processRunning) timer.Start();
            status.Text = "Не удалось установить GreenBlox";
            details.Text = message;
            actionButton.Text = processRunning ? "Отмена" : "Закрыть";
            actionButton.Enabled = true;
            closeAllowed = !processRunning;
        }

        private void LaunchGreenBlox()
        {
            string executable = Path.Combine(installDirectory, "GreenBlox.exe");
            if (!File.Exists(executable))
            {
                SetFailure("Файл GreenBlox.exe не найден в установленной папке.");
                return;
            }
            try
            {
                ProcessStartInfo start = new ProcessStartInfo();
                start.FileName = executable;
                start.WorkingDirectory = installDirectory;
                start.UseShellExecute = true;
                Process.Start(start);
                closeAllowed = true;
                Close();
            }
            catch (Exception error)
            {
                details.Text = error.Message;
                status.Text = "Не удалось запустить GreenBlox";
                actionButton.Text = "Закрыть";
                completed = false;
                closeAllowed = true;
            }
        }

        private void CleanupPartialInstall()
        {
            string programs = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "Programs");
            string fullPrograms = Path.GetFullPath(programs).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            string fullInstall = Path.GetFullPath(installDirectory);
            if (!fullInstall.StartsWith(fullPrograms, StringComparison.OrdinalIgnoreCase)) return;
            if (Directory.Exists(fullInstall)) Directory.Delete(fullInstall, true);
        }

        private void CleanupPayload()
        {
            if (String.IsNullOrEmpty(payloadPath) || !File.Exists(payloadPath)) return;
            try
            {
                File.Delete(payloadPath);
                payloadPath = null;
            }
            catch (IOException error)
            {
                details.Text = "Временный файл не удалён: " + error.Message;
            }
            catch (UnauthorizedAccessException error)
            {
                details.Text = "Нет доступа для удаления временного файла: " + error.Message;
            }
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (!closeAllowed && installerProcess != null && !installerProcess.HasExited)
            {
                e.Cancel = true;
                ActionButtonClick(this, EventArgs.Empty);
            }
            base.OnFormClosing(e);
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            timer.Stop();
            if (installerProcess == null || installerProcess.HasExited) CleanupPayload();
            base.OnFormClosed(e);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            using (GraphicsPath border = RoundedRectangle(new Rectangle(0, 0, Width - 1, Height - 1), 25))
            using (Pen pen = new Pen(Color.FromArgb(90, 90, 90), 1F))
            {
                e.Graphics.DrawPath(pen, border);
            }
        }

        private static GraphicsPath RoundedRectangle(Rectangle bounds, int radius)
        {
            int diameter = radius * 2;
            GraphicsPath path = new GraphicsPath();
            path.AddArc(bounds.X, bounds.Y, diameter, diameter, 180, 90);
            path.AddArc(bounds.Right - diameter, bounds.Y, diameter, diameter, 270, 90);
            path.AddArc(bounds.Right - diameter, bounds.Bottom - diameter, diameter, diameter, 0, 90);
            path.AddArc(bounds.X, bounds.Bottom - diameter, diameter, diameter, 90, 90);
            path.CloseFigure();
            return path;
        }
    }

    internal sealed class InstallerProgress : Control
    {
        private int position = -180;
        private bool complete;

        public InstallerProgress()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint |
                ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
        }

        public void Advance()
        {
            if (!complete)
            {
                position += 16;
                if (position > Width) position = -180;
                Invalidate();
            }
        }

        public void SetComplete()
        {
            complete = true;
            Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            using (GraphicsPath track = RoundedRectangle(new Rectangle(0, 0, Width, Height), Height / 2))
            using (SolidBrush trackBrush = new SolidBrush(Color.FromArgb(92, 92, 92)))
            {
                e.Graphics.FillPath(trackBrush, track);
                if (complete)
                {
                    using (SolidBrush fill = new SolidBrush(Color.FromArgb(245, 245, 245))) e.Graphics.FillPath(fill, track);
                }
                else
                {
                    int segmentWidth = Math.Min(190, Width);
                    Rectangle segmentBounds = new Rectangle(position, 0, segmentWidth, Height);
                    using (GraphicsPath segment = RoundedRectangle(segmentBounds, Height / 2))
                    using (SolidBrush fill = new SolidBrush(Color.FromArgb(245, 245, 245))) e.Graphics.FillPath(fill, segment);
                }
            }
        }

        private static GraphicsPath RoundedRectangle(Rectangle bounds, int radius)
        {
            int diameter = Math.Max(1, radius * 2);
            GraphicsPath path = new GraphicsPath();
            path.AddArc(bounds.X, bounds.Y, diameter, diameter, 180, 90);
            path.AddArc(bounds.Right - diameter, bounds.Y, diameter, diameter, 270, 90);
            path.AddArc(bounds.Right - diameter, bounds.Bottom - diameter, diameter, diameter, 0, 90);
            path.AddArc(bounds.X, bounds.Bottom - diameter, diameter, diameter, 90, 90);
            path.CloseFigure();
            return path;
        }
    }
}
