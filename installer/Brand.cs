// Brand resources for the window layer: official logo art (pre-rendered PNGs) and the Nunito fonts, all embedded in the exe.
// Embedded resource names:
//   Art.mark-{16,24,32,48,64,128,160,256,320}.png      official mark (16 from duskdial-16.svg, 24/32 from duskdial-32.svg, 48/64 from duskdial-64.svg, rest from duskdial-mark.svg)
//   Art.lockup-{dark,light,white}-h{28,56,84}.png        official lockup at 1x/2x/3x height (dark = for dark surfaces, light = for light, white = high contrast)
//   Font.Nunito-Bold.ttf, Font.Nunito-ExtraBold.ttf, Font.OFL.txt
// Nothing is recolored or scaled at runtime: pick the PNG whose pixel size matches the target size.
using System;
using System.Windows.Forms;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Text;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;

namespace DuskDial.Setup
{
    public static class Brand
    {
        static PrivateFontCollection fonts;
        static readonly List<GCHandle> pinned = new List<GCHandle>();   // font buffers must stay pinned while the collection lives
        static readonly string[] Fallbacks = new string[] { "Varela Round", "Segoe UI Rounded", "Trebuchet MS", "Segoe UI" };

        public static Bitmap Art(string name)
        {
            byte[] b = Setup.Resource("Art." + name + ".png");
            if (b == null) return null;
            using (MemoryStream ms = new MemoryStream(b)) return new Bitmap(new Bitmap(ms));   // detached copy: the stream can go away
        }
        public static string OflText()
        {
            byte[] b = Setup.Resource("Font.OFL.txt"); return b == null ? "" : System.Text.Encoding.UTF8.GetString(b);
        }

        // Loads the embedded Nunito files into a private collection (memory only: no file is written, no font is installed).
        static void LoadFonts()
        {
            if (fonts != null) return;
            fonts = new PrivateFontCollection();
            foreach (string n in new string[] { "Font.Nunito-ExtraBold.ttf", "Font.Nunito-Bold.ttf" })
            {
                try
                {
                    byte[] data = Setup.Resource(n); if (data == null) continue;
                    GCHandle h = GCHandle.Alloc(data, GCHandleType.Pinned); pinned.Add(h);
                    fonts.AddMemoryFont(h.AddrOfPinnedObject(), data.Length);
                }
                catch { }
            }
        }
        // GDI+ may report the Bold file as family "Nunito" (style Bold) or "Nunito Bold": pick by what the collection really contains.
        static FontFamily Family(bool extraBold)
        {
            LoadFonts();
            foreach (FontFamily f in fonts.Families)
            {
                bool xb = f.Name.IndexOf("ExtraBold", StringComparison.OrdinalIgnoreCase) >= 0;
                if (xb == extraBold && f.Name.StartsWith("Nunito", StringComparison.OrdinalIgnoreCase)) return f;
            }
            return null;
        }
        // extraBold = true -> Nunito ExtraBold (800, titles), false -> Nunito Bold (700). Only these two weights, never synthesized.
        // Falls back to the brand chain (Varela Round, Segoe UI Rounded, Trebuchet MS), then the system font.
        public static Font MakeFont(float points, bool extraBold) { return MakeFontIn(points, extraBold, GraphicsUnit.Point); }
        // Same fonts sized in logical pixels (the window draws in a 860x580 logical space scaled by the DPI factor).
        public static Font MakeFontPx(float px, bool extraBold) { return MakeFontIn(px, extraBold, GraphicsUnit.Pixel); }
        static Font MakeFontIn(float size, bool extraBold, GraphicsUnit unit)
        {
            FontFamily f = Family(extraBold);
            if (f != null)
            {
                FontStyle st = (!extraBold && f.IsStyleAvailable(FontStyle.Bold)) ? FontStyle.Bold : FontStyle.Regular;
                try { return new Font(f, size, st, unit); } catch { }
            }
            foreach (string n in Fallbacks)
            {
                try { Font x = new Font(n, size, FontStyle.Bold, unit); if (string.Equals(x.Name, n, StringComparison.OrdinalIgnoreCase)) return x; x.Dispose(); } catch { }
            }
            return new Font(SystemFonts.MessageBoxFont.FontFamily, size, FontStyle.Bold, unit);
        }
        public static bool NunitoLoaded { get { return Family(false) != null && Family(true) != null; } }
            // Window icons come from the exe's own icon resource (the multi-frame DuskDial.ico: 16/24/32/48/64/128/256, PNG frames), picked per size
        // by the shell loader, so the 16 px caption icon is the dedicated 16 px art and the taskbar icon is the 32/48 art. System.Drawing.Icon cannot read those PNG frames.
        [System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern uint PrivateExtractIcons(string file, int index, int cx, int cy, IntPtr[] icons, uint[] ids, uint count, uint flags);
        [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool DestroyIcon(IntPtr h);
        public static IntPtr NativeIconHandle(int size)
        {
            try { IntPtr[] h = new IntPtr[1]; uint[] id = new uint[1]; uint n = PrivateExtractIcons(Application.ExecutablePath, 0, size, size, h, id, 1, 0); return n > 0 ? h[0] : IntPtr.Zero; }
            catch { return IntPtr.Zero; }
        }
        public static System.Drawing.Icon AppIcon(int size)
        {
            IntPtr h = NativeIconHandle(size > 0 ? size : 32); if (h == IntPtr.Zero) return null;
            using (System.Drawing.Icon tmp = System.Drawing.Icon.FromHandle(h)) { System.Drawing.Icon c = (System.Drawing.Icon)tmp.Clone(); DestroyIcon(h); return c; }
        }}
}
