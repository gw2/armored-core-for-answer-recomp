# The status window of tools\run_tests.ps1: a small window that shows the status file as it changes (the test
# running, passes and failures so far, the time). It opens on a screen other than the main one when there is one
# (the game windows are on the main screen), in that screen's top left corner, and is never made the active
# window. It stays up after the run with the results, until it is closed.
param([Parameter(Mandatory)][string]$StatusFile)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
if (-not ('QuietForm' -as [type])) {
Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition @'
public class QuietForm : System.Windows.Forms.Form {
    protected override bool ShowWithoutActivation { get { return true; } }
    protected override System.Windows.Forms.CreateParams CreateParams {
        get { var p = base.CreateParams; p.ExStyle |= 0x08000000; return p; }   // WS_EX_NOACTIVATE: clicks do not take the focus either
    }
}
'@
}
$f = New-Object QuietForm
$f.Text = 'For Answer tests'
$f.StartPosition = 'Manual'
$f.Size = New-Object Drawing.Size(760, 360)
$other = @([Windows.Forms.Screen]::AllScreens | Where-Object { -not $_.Primary })
$area = if ($other.Count) { $other[0].WorkingArea } else { [Windows.Forms.Screen]::PrimaryScreen.WorkingArea }
$f.Location = if ($other.Count) { New-Object Drawing.Point($area.X, $area.Y) } else { New-Object Drawing.Point(($area.Right - 760), ($area.Bottom - 360)) }
$box = New-Object Windows.Forms.Label
$box.Dock = 'Fill'; $box.Font = New-Object Drawing.Font('Consolas', 10); $box.BackColor = 'Black'; $box.ForeColor = 'Gainsboro'
$f.Controls.Add($box)
$timer = New-Object Windows.Forms.Timer
$timer.Interval = 500
$timer.Add_Tick({
    $t = Get-Content $StatusFile -ErrorAction SilentlyContinue
    if ($t) {
        $box.Text = ($t -join "`r`n")
        $box.ForeColor = if ($t -match '\bFAIL\b') { 'LightSalmon' } elseif ($t[1] -eq 'done') { 'LightGreen' } else { 'Gainsboro' }
    }
})
$timer.Start()
[Windows.Forms.Application]::Run($f)
