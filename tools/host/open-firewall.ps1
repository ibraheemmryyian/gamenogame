# Lets other computers reach the HUSH server through Windows Firewall. Optional: Windows usually asks the first time
# the server starts, and clicking "Allow access" there does the same thing.
# Run it from an administrator PowerShell:   powershell -File tools\host\open-firewall.ps1 -Port 3000
# Undo it later:                              Remove-NetFirewallRule -DisplayName "HUSH server (TCP 3000)"
param([int]$Port = 3000)
$name = "HUSH server (TCP $Port)"
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
  Write-Host "This needs an administrator PowerShell. Right-click PowerShell, choose 'Run as administrator', and run it again."
  exit 1
}
if (Get-NetFirewallRule -DisplayName $name -ErrorAction SilentlyContinue) { Write-Host "The rule '$name' is already there."; exit 0 }
New-NetFirewallRule -DisplayName $name -Direction Inbound -Protocol TCP -LocalPort $Port -Action Allow -Profile Any | Out-Null
Write-Host "Added '$name'. Friends can now reach port $Port on this PC (your router still needs to forward it for people outside your home)."
