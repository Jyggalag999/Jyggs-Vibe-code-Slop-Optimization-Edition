// Western theme for the NVGX Preset Converter. C# 5 only (built by the .NET Framework csc.exe).
// How to wire it in: UI_THEME.md, next to this file.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace PresetConvert
{
	static class Theme
	{
		public static readonly Color Night = Color.FromArgb(28, 14, 8);
		public static readonly Color Wood = Color.FromArgb(45, 24, 14);
		public static readonly Color WoodLight = Color.FromArgb(58, 33, 19);
		public static readonly Color Outline = Color.FromArgb(52, 24, 10);
		public static readonly Color Saddle = Color.FromArgb(104, 60, 28);
		public static readonly Color Gold = Color.FromArgb(240, 188, 100);
		public static readonly Color Amber = Color.FromArgb(222, 160, 78);
		public static readonly Color Cream = Color.FromArgb(255, 244, 214);
		public static readonly Color Dim = Color.FromArgb(158, 132, 100);
		public static readonly Color Alert = Color.FromArgb(255, 128, 96);

		static readonly PrivateFontCollection Fonts = new PrivateFontCollection();

		[DllImport("gdi32.dll")]
		static extern IntPtr AddFontMemResourceEx(IntPtr font, uint size, IntPtr reserved, ref uint count);
		[DllImport("dwmapi.dll")]
		static extern int DwmSetWindowAttribute(IntPtr window, int attribute, ref int value, int size);

		static Theme()
		{
			var bytes = Bytes("Rye.ttf");
			var memory = Marshal.AllocCoTaskMem(bytes.Length);
			Marshal.Copy(bytes, 0, memory, bytes.Length);
			Fonts.AddMemoryFont(memory, bytes.Length);
			uint count = 0;
			AddFontMemResourceEx(memory, (uint)bytes.Length, IntPtr.Zero, ref count);
		}

		public static byte[] Bytes(string name)
		{
			using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
			using (var copy = new MemoryStream())
			{
				stream.CopyTo(copy);
				return copy.ToArray();
			}
		}

		public static Font Rye(float size)
		{
			return new Font(Fonts.Families[0], size, FontStyle.Regular);
		}

		public static void Window(Form form)
		{
			form.BackColor = Night;
			form.ForeColor = Cream;
			using (var stream = new MemoryStream(Bytes("app.ico")))
				form.Icon = new Icon(stream);
			form.HandleCreated += (s, e) =>
			{
				Dwm(form.Handle, 20, 1);
				Dwm(form.Handle, 35, ColorTranslator.ToWin32(Night));
				Dwm(form.Handle, 36, ColorTranslator.ToWin32(Gold));
				Dwm(form.Handle, 34, ColorTranslator.ToWin32(Saddle));
			};
		}

		static void Dwm(IntPtr window, int attribute, int value)
		{
			DwmSetWindowAttribute(window, attribute, ref value, 4);
		}

		public static GraphicsPath Rounded(Rectangle r, int radius)
		{
			int d = radius * 2;
			var path = new GraphicsPath();
			path.AddArc(r.X, r.Y, d, d, 180, 90);
			path.AddArc(r.Right - d, r.Y, d, d, 270, 90);
			path.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
			path.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
			path.CloseFigure();
			return path;
		}

		public static void Heading(Graphics g, string text, float pixels, Rectangle area)
		{
			using (var path = new GraphicsPath())
			using (var format = new StringFormat(StringFormat.GenericTypographic))
			{
				format.Alignment = StringAlignment.Center;
				format.LineAlignment = StringAlignment.Center;
				path.AddString(text, Fonts.Families[0], (int)FontStyle.Regular, pixels, area, format);
				var box = path.GetBounds();
				if (box.Width < 1 || box.Height < 1) return;
				g.SmoothingMode = SmoothingMode.AntiAlias;
				using (var pen = new Pen(Outline, Math.Max(3f, pixels / 7f)) { LineJoin = LineJoin.Round })
					g.DrawPath(pen, path);
				using (var face = new LinearGradientBrush(new RectangleF(box.X, box.Y - 1, box.Width, box.Height + 2), Cream, Amber, 90f))
					g.FillPath(face, path);
			}
		}

		public static void Star(Graphics g, float cx, float cy, float r)
		{
			var points = new PointF[10];
			for (int i = 0; i < 10; i++)
			{
				float k = i % 2 == 0 ? r : r * 0.42f;
				double a = -Math.PI / 2 + i * Math.PI / 5;
				points[i] = new PointF(cx + k * (float)Math.Cos(a), cy + k * (float)Math.Sin(a));
			}
			g.SmoothingMode = SmoothingMode.AntiAlias;
			using (var fill = new SolidBrush(Gold))
				g.FillPolygon(fill, points);
		}
	}

	// A list with its own scroll bar: Windows' list and text box bars cannot be coloured. With no columns it shows
	// wrapped text (the help page and the error list).
	class WesternList : Control
	{
		const int Bar = 16;
		const TextFormatFlags Cell = TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis |
			TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine;

		string[] Titles = new string[0];
		int[] Weights = new int[0];
		List<string[]> Rows = new List<string[]>();
		string Paragraphs;
		int Top1, Picked = -1, Grab = -1, WrappedFor;

		public event Action<string[]> RowPicked;

		public WesternList()
		{
			SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint |
				ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
			TabStop = true;
			Font = Theme.Rye(9f);
		}

		public void Fill(string[] titles, int[] weights, IEnumerable<string[]> rows)
		{
			Titles = titles;
			Weights = weights;
			Rows = new List<string[]>(rows);
			Paragraphs = null;
			Top1 = 0;
			Picked = -1;
			Invalidate();
		}

		public void Show(string text)
		{
			Titles = new string[0];
			Paragraphs = text.Replace("\r\n", "\n");
			Rows = new List<string[]>();
			Top1 = WrappedFor = 0;
			Picked = -1;
			Invalidate();
		}

		int Line { get { return Font.Height + 7; } }
		int Header { get { return Titles.Length > 0 ? Font.Height + 12 : 4; } }
		int Fits { get { return Math.Max(1, (Height - Header - 2) / Line); } }
		int Last { get { return Math.Max(0, Rows.Count - Fits); } }

		// Breaks the paragraphs into lines that fit; continuation lines keep the indent.
		void Wrap()
		{
			if (Paragraphs == null || WrappedFor == Width) return;
			WrappedFor = Width;
			Rows = new List<string[]>();
			int room = Math.Max(100, Width - Bar - 20);
			foreach (var paragraph in Paragraphs.Split('\n'))
			{
				int lead = paragraph.Length - paragraph.TrimStart(' ').Length;
				string indent = new string(' ', lead), line = indent;
				foreach (var word in paragraph.Trim().Split(' '))
				{
					string longer = line.Trim().Length == 0 ? indent + word : line + " " + word;
					if (line.Trim().Length > 0 && TextRenderer.MeasureText(longer, Font, Size.Empty, TextFormatFlags.NoPrefix).Width > room)
					{
						Rows.Add(new[] { line });
						line = indent + word;
					}
					else line = longer;
				}
				Rows.Add(new[] { line });
			}
		}

		Rectangle Track { get { return new Rectangle(Width - Bar - 1, Header, Bar, Math.Max(0, Height - Header - 1)); } }

		Rectangle Thumb
		{
			get
			{
				var track = Track;
				int size = Math.Max(28, track.Height * Fits / Math.Max(1, Rows.Count));
				int y = track.Y + (Last == 0 ? 0 : (int)((long)(track.Height - size) * Top1 / Last));
				return new Rectangle(track.X + 3, y + 1, track.Width - 6, size - 2);
			}
		}

		void ScrollTo(int row)
		{
			Top1 = Math.Max(0, Math.Min(Last, row));
			Invalidate();
		}

		void Pick(int row)
		{
			if (Rows.Count == 0 || Paragraphs != null) return;
			Picked = Math.Max(0, Math.Min(Rows.Count - 1, row));
			if (Picked < Top1) Top1 = Picked;
			if (Picked >= Top1 + Fits) Top1 = Picked - Fits + 1;
			Invalidate();
			if (RowPicked != null) RowPicked(Rows[Picked]);
		}

		protected override void OnPaint(PaintEventArgs e)
		{
			var g = e.Graphics;
			Wrap();
			Top1 = Math.Min(Top1, Last);
			g.Clear(Theme.Wood);
			int room = Width - (Rows.Count > Fits ? Bar : 0) - 2;
			int total = 0;
			foreach (var w in Weights) total += w;

			if (Titles.Length > 0)
			{
				using (var back = new SolidBrush(Theme.Saddle))
					g.FillRectangle(back, 0, 0, Width, Header);
				using (var gold = new Pen(Theme.Gold))
					g.DrawLine(gold, 0, Header - 1, Width, Header - 1);
			}

			int y = Header;
			for (int row = Top1; row < Rows.Count && y + Line <= Height; row++, y += Line)
			{
				if (Paragraphs == null)
					using (var back = new SolidBrush(row == Picked ? Theme.Saddle : row % 2 == 0 ? Theme.Wood : Theme.WoodLight))
						g.FillRectangle(back, 0, y, room, Line);
				if (Titles.Length == 0)
				{
					TextRenderer.DrawText(g, Rows[row][0], Font, new Rectangle(8, y, room - 8, Line), Theme.Cream, Cell);
					continue;
				}
				for (int i = 0, x = 0; i < Titles.Length; x += room * Weights[i] / total, i++)
					TextRenderer.DrawText(g, Rows[row][i], Font, new Rectangle(x + 6, y, room * Weights[i] / total - 10, Line), Theme.Cream, Cell);
			}
			for (int i = 0, x = 0; i < Titles.Length; x += room * Weights[i] / total, i++)
				TextRenderer.DrawText(g, Titles[i], Font, new Rectangle(x + 6, 0, room * Weights[i] / total - 10, Header), Theme.Gold, Cell);

			if (Rows.Count > Fits)
			{
				using (var back = new SolidBrush(Theme.Night))
					g.FillRectangle(back, Track);
				g.SmoothingMode = SmoothingMode.AntiAlias;
				var thumb = Thumb;
				using (var path = Theme.Rounded(thumb, 4))
				using (var fill = new LinearGradientBrush(thumb, Theme.Amber, Theme.Saddle, 0f))
				using (var edge = new Pen(Theme.Gold))
				{
					g.FillPath(fill, path);
					g.DrawPath(edge, path);
				}
				Theme.Star(g, thumb.X + thumb.Width / 2f, thumb.Y + thumb.Height / 2f, 4);
			}
		}

		protected override void OnMouseDown(MouseEventArgs e)
		{
			base.OnMouseDown(e);
			Focus();
			if (e.Button != MouseButtons.Left) return;
			if (Rows.Count > Fits && e.X >= Track.X)
			{
				var thumb = Thumb;
				if (e.Y >= thumb.Top && e.Y <= thumb.Bottom) Grab = e.Y - thumb.Y;
				else ScrollTo(Top1 + (e.Y < thumb.Y ? -Fits : Fits));
			}
			else if (e.Y >= Header) Pick(Top1 + (e.Y - Header) / Line);
		}

		protected override void OnMouseMove(MouseEventArgs e)
		{
			base.OnMouseMove(e);
			if (Grab < 0) return;
			int travel = Track.Height - Thumb.Height - 2;
			if (travel > 0) ScrollTo((int)((long)(e.Y - Grab - Track.Y) * Last / travel));
		}

		protected override void OnMouseUp(MouseEventArgs e) { Grab = -1; base.OnMouseUp(e); }
		protected override void OnMouseEnter(EventArgs e) { if (FindForm() == Form.ActiveForm) Focus(); base.OnMouseEnter(e); }
		protected override void OnMouseWheel(MouseEventArgs e) { ScrollTo(Top1 - Math.Sign(e.Delta) * 3); }

		protected override bool IsInputKey(Keys key)
		{
			return key == Keys.Up || key == Keys.Down || base.IsInputKey(key);
		}

		protected override void OnKeyDown(KeyEventArgs e)
		{
			base.OnKeyDown(e);
			int step = e.KeyCode == Keys.Up ? -1 : e.KeyCode == Keys.Down ? 1 : e.KeyCode == Keys.PageUp ? -Fits :
				e.KeyCode == Keys.PageDown ? Fits : e.KeyCode == Keys.Home ? -Rows.Count : e.KeyCode == Keys.End ? Rows.Count : 0;
			if (step != 0)
			{
				if (Paragraphs != null) ScrollTo(Top1 + step);
				else Pick(Math.Max(0, Picked) + step);
			}
			else if (e.Control && e.KeyCode == Keys.C)
			{
				// the picked row, or everything when none is picked
				var text = Paragraphs ?? (Picked >= 0 ? string.Join("\t", Rows[Picked]) :
					string.Join("\r\n", Rows.ConvertAll(r => string.Join("\t", r))));
				if (text.Length > 0) Clipboard.SetText(text);
			}
		}
	}

	// A big heading over a few lines of text: what just happened.
	class WesternNotice : Control
	{
		string Title = "", Body = "";
		bool Bad;

		public WesternNotice()
		{
			SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
			Font = Theme.Rye(10.5f);
		}

		public void Say(string title, string body, bool bad)
		{
			Title = title;
			Body = body;
			Bad = bad;
			Invalidate();
			Update();
		}

		protected override void OnPaint(PaintEventArgs e)
		{
			var g = e.Graphics;
			g.Clear(Theme.Night);
			if (Width < 40 || Height < 40) return;
			int head = Math.Min(64, Height / 2);
			if (Bad)
				using (var big = Theme.Rye(22f))
					TextRenderer.DrawText(g, Title, big, new Rectangle(0, 0, Width, head), Theme.Alert,
						TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
			else Theme.Heading(g, Title, head * 0.7f, new Rectangle(0, 0, Width, head));
			TextRenderer.DrawText(g, Body, Font, new Rectangle(12, head + 8, Width - 24, Height - head - 8), Theme.Cream,
				TextFormatFlags.HorizontalCenter | TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix);
		}
	}

	class WesternPlank : Control
	{
		readonly Image Picture = Image.FromStream(new MemoryStream(Theme.Bytes("plank.jpg")));
		public string Title = "";

		public WesternPlank()
		{
			SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
		}

		protected override void OnTextChanged(EventArgs e)
		{
			base.OnTextChanged(e);
			Invalidate();
		}

		protected override void OnPaint(PaintEventArgs e)
		{
			var g = e.Graphics;
			g.Clear(Theme.Night);
			var outer = new Rectangle(1, 1, Width - 3, Height - 3);
			if (outer.Width < 40 || outer.Height < 40) return;
			g.SmoothingMode = SmoothingMode.AntiAlias;
			using (var clip = Theme.Rounded(outer, 12))
			{
				g.SetClip(clip);
				float scale = Math.Max((float)Width / Picture.Width, (float)Height / Picture.Height);
				g.DrawImage(Picture, (Width - Picture.Width * scale) / 2, (Height - Picture.Height * scale) / 2, Picture.Width * scale, Picture.Height * scale);
				g.ResetClip();
				using (var dark = new Pen(Theme.Outline, 4))
					g.DrawPath(dark, clip);
			}
			using (var inner = Theme.Rounded(Rectangle.Inflate(outer, -5, -5), 8))
			using (var gold = new Pen(Theme.Gold, 1.5f))
				g.DrawPath(gold, inner);

			float unit = Height / 100f;
			Theme.Heading(g, Title, 30 * unit, new Rectangle(0, (int)(8 * unit), Width, (int)(40 * unit)));
			float mid = Width / 2f, y = 56 * unit, half = Math.Min(Width * 0.32f, 280);
			using (var rule = new Pen(Theme.Gold, 2))
			{
				g.DrawLine(rule, mid - half, y, mid - 14, y);
				g.DrawLine(rule, mid + 14, y, mid + half, y);
			}
			Theme.Star(g, mid, y, 8);
			TextRenderer.DrawText(g, Text, Font, new Rectangle(8, (int)(65 * unit), Width - 16, (int)(30 * unit)), Theme.Cream,
				TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.WordBreak | TextFormatFlags.PreserveGraphicsClipping);
		}
	}

	class WesternButton : Button
	{
		bool Hover, Down;

		public WesternButton()
		{
			SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
			Font = Theme.Rye(9.5f);
		}

		protected override void OnMouseEnter(EventArgs e) { Hover = true; Invalidate(); base.OnMouseEnter(e); }
		protected override void OnMouseLeave(EventArgs e) { Hover = Down = false; Invalidate(); base.OnMouseLeave(e); }
		protected override void OnMouseDown(MouseEventArgs e) { Down = true; Invalidate(); base.OnMouseDown(e); }
		protected override void OnMouseUp(MouseEventArgs e) { Down = false; Invalidate(); base.OnMouseUp(e); }

		public override Size GetPreferredSize(Size proposed)
		{
			var text = TextRenderer.MeasureText(Text, Font);
			return new Size(Math.Max(MinimumSize.Width, text.Width + 28), Math.Max(MinimumSize.Height, text.Height + 10));
		}

		protected override void OnPaint(PaintEventArgs e)
		{
			var g = e.Graphics;
			g.Clear(Parent != null && Parent.BackColor.A == 255 ? Parent.BackColor : Theme.Night);
			g.SmoothingMode = SmoothingMode.AntiAlias;
			var r = new Rectangle(1, 1, Width - 3, Height - 3);
			var top = !Enabled ? Theme.WoodLight : Hover ? Color.FromArgb(150, 92, 44) : Theme.Saddle;
			var bottom = !Enabled ? Theme.Wood : Theme.Outline;
			using (var path = Theme.Rounded(r, 6))
			using (var fill = new LinearGradientBrush(ClientRectangle, Down ? bottom : top, Down ? top : bottom, 90f))
			using (var edge = new Pen(Enabled ? Theme.Gold : Theme.Saddle, Focused && ShowFocusCues ? 2.5f : 1.2f))
			{
				g.FillPath(fill, path);
				g.DrawPath(edge, path);
			}
			TextRenderer.DrawText(g, Text, Font, r, Enabled ? Theme.Cream : Theme.Dim,
				TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
		}
	}

	class WesternCheck : CheckBox
	{
		public WesternCheck()
		{
			SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
		}

		public override Size GetPreferredSize(Size proposed)
		{
			var text = TextRenderer.MeasureText(Text, Font);
			int box = text.Height;
			return new Size(box + text.Width + 10, box + 6);
		}

		protected override void OnPaint(PaintEventArgs e)
		{
			var g = e.Graphics;
			g.Clear(Parent != null && Parent.BackColor.A == 255 ? Parent.BackColor : Theme.Night);
			int side = Math.Min(Height - 4, Font.Height);
			var box = new Rectangle(1, (Height - side) / 2, side, side);
			using (var back = new SolidBrush(Theme.Wood))
				g.FillRectangle(back, box);
			using (var edge = new Pen(Theme.Gold, Focused && ShowFocusCues ? 2f : 1f))
				g.DrawRectangle(edge, box);
			if (Checked) Theme.Star(g, box.X + side / 2f + 0.5f, box.Y + side / 2f + 1f, side * 0.48f);
			TextRenderer.DrawText(g, Text, Font, new Rectangle(box.Right + 6, 0, Width - box.Right - 6, Height), Theme.Cream,
				TextFormatFlags.Left | TextFormatFlags.VerticalCenter);
		}
	}

	// Replaces TabControl, whose tab strip cannot be recoloured properly.
	class WesternTabs : Panel
	{
		readonly FlowLayoutPanel Strip = new FlowLayoutPanel();
		readonly Panel Body = new Panel();
		readonly List<WesternTab> Buttons = new List<WesternTab>();
		readonly List<Control> Pages = new List<Control>();
		int Current = -1;

		public WesternTabs()
		{
			Strip.Dock = DockStyle.Top;
			Strip.Height = 34;
			Strip.WrapContents = false;
			Strip.BackColor = Theme.Night;
			Body.Dock = DockStyle.Fill;
			Body.BackColor = Theme.Wood;
			Body.Padding = new Padding(2);
			Body.Paint += (s, e) =>
			{
				using (var gold = new Pen(Theme.Gold))
					e.Graphics.DrawRectangle(gold, 0, 0, Body.Width - 1, Body.Height - 1);
			};
			Body.Resize += (s, e) => Body.Invalidate();
			Controls.Add(Body);
			Controls.Add(Strip);
		}

		public void Add(string title, Control page)
		{
			int index = Pages.Count;
			var tab = new WesternTab { Text = title, Margin = new Padding(0, 0, 3, 0) };
			tab.Click += (s, e) => SelectedIndex = index;
			page.Dock = DockStyle.Fill;
			page.Visible = false;
			Buttons.Add(tab);
			Pages.Add(page);
			Strip.Controls.Add(tab);
			Body.Controls.Add(page);
			tab.Size = tab.GetPreferredSize(Size.Empty);
			if (Current < 0) SelectedIndex = 0;
		}

		public void SetTitle(int index, string title)
		{
			Buttons[index].Text = title;
			Buttons[index].Size = Buttons[index].GetPreferredSize(Size.Empty);
			Buttons[index].Invalidate();
		}

		public int SelectedIndex
		{
			get { return Current; }
			set
			{
				Current = value;
				for (int i = 0; i < Pages.Count; i++)
				{
					Pages[i].Visible = i == value;
					Buttons[i].Selected = i == value;
					Buttons[i].Invalidate();
				}
			}
		}
	}

	class WesternTab : Button
	{
		public bool Selected;

		public WesternTab()
		{
			SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint, true);
			Font = Theme.Rye(9f);
		}

		public override Size GetPreferredSize(Size proposed)
		{
			var text = TextRenderer.MeasureText(Text, Font);
			return new Size(text.Width + 24, Math.Max(32, text.Height + 10));
		}

		protected override void OnPaint(PaintEventArgs e)
		{
			var g = e.Graphics;
			g.Clear(Selected ? Theme.Saddle : Theme.Wood);
			using (var edge = new Pen(Selected ? Theme.Gold : Theme.Saddle))
				g.DrawRectangle(edge, 0, 0, Width - 1, Height - 1);
			if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(g, Rectangle.Inflate(ClientRectangle, -3, -3));
			TextRenderer.DrawText(g, Text, Font, ClientRectangle, Selected ? Theme.Cream : Theme.Gold,
				TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
		}
	}
}
