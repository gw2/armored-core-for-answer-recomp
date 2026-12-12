# Compares two full-size screenshots (see drive.ps1 -Full) pixel by pixel.
# Prints how many pixels differ by more than -Threshold in any colour channel,
# and the mean difference, ignoring the given rectangles (x0,y0,x1,y1; use them
# for things that move, such as the selected row's highlight or an FPS counter).
#
#   shot_diff.ps1 a.png b.png [-Threshold 6] [-Skip "0,0,80,50","0,700,3440,770"]
param([string]$A, [string]$B, [int]$Threshold = 6, [string[]]$Skip = @(), [switch]$Grid)

Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Drawing; using System.Drawing.Imaging;
public static class ShotDiff {
  public static bool GRID = false;
  public static string Run(string a, string b, int threshold, int[][] skip) {
    using (var ba = new Bitmap(a)) using (var bb = new Bitmap(b)) {
      if (ba.Width != bb.Width || ba.Height != bb.Height) return "size differs: " + ba.Size + " vs " + bb.Size;
      int w = ba.Width, h = ba.Height;
      var ra = new Rectangle(0, 0, w, h);
      var da = ba.LockBits(ra, ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
      var db = bb.LockBits(ra, ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
      byte[] pa = new byte[da.Stride * h], pb = new byte[db.Stride * h];
      System.Runtime.InteropServices.Marshal.Copy(da.Scan0, pa, 0, pa.Length);
      System.Runtime.InteropServices.Marshal.Copy(db.Scan0, pb, 0, pb.Length);
      ba.UnlockBits(da); bb.UnlockBits(db);
      long differing = 0, counted = 0; double total = 0;
      int gx = 12, gy = 6; long[,] cell = new long[gy, gx];
      for (int y = 0; y < h; y++) {
        bool skipRow = false;
        for (int s = 0; s < skip.Length; s++) if (y >= skip[s][1] && y < skip[s][3]) { skipRow = true; break; }
        for (int x = 0; x < w; x++) {
          bool skipPx = false;
          if (skipRow) for (int s = 0; s < skip.Length; s++)
            if (x >= skip[s][0] && x < skip[s][2] && y >= skip[s][1] && y < skip[s][3]) { skipPx = true; break; }
          if (skipPx) continue;
          int i = y * da.Stride + x * 4;
          int d = Math.Max(Math.Abs(pa[i] - pb[i]), Math.Max(Math.Abs(pa[i + 1] - pb[i + 1]), Math.Abs(pa[i + 2] - pb[i + 2])));
          counted++; total += d;
          if (d > threshold) { differing++; cell[y * gy / h, x * gx / w]++; }
        }
      }
      string grid = ""; for (int r = 0; r < gy; r++) { for (int c = 0; c < gx; c++) grid += cell[r, c].ToString().PadLeft(6); grid += Environment.NewLine; }
      return (GRID ? grid : "") + string.Format("{0}x{1}: {2} of {3} pixels differ by more than {4} ({5:F4}%), mean difference {6:F4}",
                           w, h, differing, counted, threshold, 100.0 * differing / Math.Max(1, counted), total / Math.Max(1, counted));
    }
  }
}
"@
$rects = @()
foreach ($s in $Skip) { $rects += , ([int[]]($s.Split(',') | ForEach-Object { [int]$_ })) }
[ShotDiff]::GRID = [bool]$Grid; [ShotDiff]::Run($A, $B, $Threshold, [int[][]]$rects)
