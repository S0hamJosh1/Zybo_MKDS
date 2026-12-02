param(
    [Parameter(Mandatory=$true)][string]$Image,
    [Parameter(Mandatory=$true)][int]$DiskNumber,
    [Parameter(Mandatory=$true)][string]$ExpectedDiskId,
    [Parameter(Mandatory=$true)][long]$ExpectedDiskBytes,
    [Parameter(Mandatory=$true)][string]$ExpectedImageSha256,
    [Parameter(Mandatory=$true)][string]$LogPath,
    [switch]$Write,
    [switch]$SkipReadback
)
# The caller must explicitly authorize erasing the identified removable card.
# Without -Write this only checks the target and the image.
$ErrorActionPreference = 'Stop'
$resultPath = $LogPath + '.result.json'
Start-Transcript -LiteralPath $LogPath -Force
$diskStream = $null
$imageStream = $null
$hash = $null
$readbackHash = $null
$verified = $false
$volumeHandles = [Collections.Generic.List[Microsoft.Win32.SafeHandles.SafeFileHandle]]::new()
[long]$written = 0
try {
    if ($SkipReadback -and -not $Write) { throw '-SkipReadback requires -Write.' }
    $source = Get-Item -LiteralPath $Image
    if ($source.PSIsContainer -or $source.Extension -ne '.img' -or
        $source.Length -lt 1MB -or ($source.Length % 512) -ne 0) {
        throw 'Expected a sector-aligned regular .img file.'
    }
    if ($ExpectedImageSha256 -notmatch '^[a-fA-F0-9]{64}$') { throw 'Invalid expected SHA256.' }
    $disk = Get-Disk -Number $DiskNumber
    if ($disk.IsBoot -or $disk.IsSystem -or $disk.IsReadOnly -or
        $disk.UniqueId -ne $ExpectedDiskId -or $disk.Size -ne $ExpectedDiskBytes -or
        $disk.FriendlyName -ne 'SD Card Reader - SE' -or $source.Length -gt $disk.Size) {
        throw 'Disk identity or safety check failed. No disk was changed.'
    }
    $sourceRoot = [IO.Path]::GetPathRoot($source.FullName)
    if ($sourceRoot -notmatch '^[A-Za-z]:\\$') { throw 'Stage the image on a local Windows drive first.' }
    $sourcePartition = Get-Partition -DriveLetter $sourceRoot.Substring(0,1)
    if ($sourcePartition.DiskNumber -eq $DiskNumber) { throw 'Image is on the target disk.' }
    Write-Output "Checking image SHA256: $($source.FullName)"
    $actual = (Get-FileHash -LiteralPath $source.FullName -Algorithm SHA256).Hash
    if ($actual -ne $ExpectedImageSha256) { throw 'Image checksum mismatch. No disk was changed.' }
    $disk | Select-Object Number,FriendlyName,UniqueId,Size,IsBoot,IsSystem | Format-List
    if ($Write) {
        $admin = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
        if (-not $admin.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
            throw 'Administrator access is required to write the SD card.'
        }
        # Recheck immediately before the destructive operation.
        $disk = Get-Disk -Number $DiskNumber
        if ($disk.IsBoot -or $disk.IsSystem -or $disk.IsReadOnly -or $disk.IsOffline -or
            $disk.UniqueId -ne $ExpectedDiskId -or
            $disk.Size -ne $ExpectedDiskBytes -or $disk.FriendlyName -ne 'SD Card Reader - SE') {
            throw 'Target changed during image validation.'
        }
        if ($disk.PartitionStyle -notin @('MBR','RAW')) {
            throw 'Expected an MBR or blank SD card; refusing to leave a stale GPT backup.'
        }
        # Keep existing Windows volumes locked through the complete readback.
        # Clear-Disk releases old volumes and can allow an early automatic mount.
        # https://learn.microsoft.com/windows/win32/api/winioctl/ni-winioctl-fsctl_lock_volume
        Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
public static class ZyboSdVolume {
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern SafeFileHandle CreateFile(string name, uint access, uint share,
        IntPtr security, uint creation, uint flags, IntPtr template);
    [DllImport("kernel32.dll", SetLastError=true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool DeviceIoControl(SafeFileHandle handle, uint code,
        IntPtr input, uint inputBytes, IntPtr output, uint outputBytes,
        out uint returned, IntPtr overlapped);
    public static SafeFileHandle Lock(string path) {
        var handle = CreateFile(path, 0xC0000000, 3, IntPtr.Zero, 3, 0, IntPtr.Zero);
        if (handle.IsInvalid) {
            int error = Marshal.GetLastWin32Error();
            handle.Dispose();
            throw new Win32Exception(error, "Cannot open SD volume " + path);
        }
        try {
            uint returned;
            if (!DeviceIoControl(handle, 0x00090018, IntPtr.Zero, 0,
                IntPtr.Zero, 0, out returned, IntPtr.Zero))
                throw new Win32Exception(Marshal.GetLastWin32Error(), "Cannot lock SD volume " + path);
            if (!DeviceIoControl(handle, 0x00090020, IntPtr.Zero, 0,
                IntPtr.Zero, 0, out returned, IntPtr.Zero))
                throw new Win32Exception(Marshal.GetLastWin32Error(), "Cannot dismount SD volume " + path);
            return handle;
        } catch { handle.Dispose(); throw; }
    }
}
'@
        $volumePaths = Get-Partition -DiskNumber $DiskNumber | ForEach-Object { $_.AccessPaths } |
            Where-Object { $_ -and $_.StartsWith('\\?\Volume{', [StringComparison]::OrdinalIgnoreCase) } |
            Select-Object -Unique
        foreach ($volumePath in $volumePaths) {
            $volumeHandles.Add([ZyboSdVolume]::Lock($volumePath.TrimEnd('\')))
            Write-Output "Locked and dismounted $volumePath"
        }
        Write-Output "Replacing the SD disk $DiskNumber partition table and filesystems from the verified image."
        $devicePath = '\\.\PhysicalDrive' + $DiskNumber
        $imageStream = [IO.File]::OpenRead($source.FullName)
        $diskStream = [IO.FileStream]::new($devicePath, [IO.FileMode]::Open,
            [IO.FileAccess]::ReadWrite, [IO.FileShare]::ReadWrite, 512KB, [IO.FileOptions]::WriteThrough)
        $buffer = New-Object byte[] (512KB)
        [long]$nextReport = 256MB
        while (($count = $imageStream.Read($buffer, 0, $buffer.Length)) -gt 0) {
            $diskStream.Write($buffer, 0, $count)
            $written += $count
            if ($written -ge $nextReport) {
                Write-Output ("Written {0:N0} / {1:N0} MiB" -f ($written/1MB), ($source.Length/1MB))
                $nextReport += 256MB
            }
        }
        $diskStream.Flush($true)
        $imageStream.Dispose(); $imageStream = $null
        if ($written -ne $source.Length) { throw 'Short image write.' }
        if ($SkipReadback) {
            Write-Output 'UNVERIFIED: full write completed; SD readback skipped at caller request.'
        } else {
            $diskStream.Position = 0
            $hash = [Security.Cryptography.SHA256]::Create()
            [long]$remaining = $source.Length
            [long]$nextReadReport = 256MB
            Write-Output 'Reading back the full image from the SD card for verification.'
            while ($remaining -gt 0) {
                $want = [int][Math]::Min([long]$buffer.Length, $remaining)
                $count = $diskStream.Read($buffer, 0, $want)
                if ($count -le 0) { throw 'Short SD readback.' }
                [void]$hash.TransformBlock($buffer, 0, $count, $buffer, 0)
                $remaining -= $count
                $readBytes = $source.Length - $remaining
                if ($readBytes -ge $nextReadReport) {
                    Write-Output ("Read back {0:N0} / {1:N0} MiB" -f ($readBytes/1MB), ($source.Length/1MB))
                    $nextReadReport += 256MB
                }
            }
            [void]$hash.TransformFinalBlock([byte[]]@(), 0, 0)
            $readbackHash = [BitConverter]::ToString($hash.Hash).Replace('-', '')
            $hash.Dispose(); $hash = $null
            if ($readbackHash -ne $ExpectedImageSha256) { throw "SD readback checksum mismatch: $readbackHash" }
            $verified = $true
            Write-Output "PASS: SD image readback matches $readbackHash"
        }
        $diskStream.Dispose(); $diskStream = $null
        foreach ($handle in $volumeHandles) { $handle.Dispose() }
        $volumeHandles.Clear()
        Update-Disk -Number $DiskNumber
        Get-Partition -DiskNumber $DiskNumber | Format-Table PartitionNumber,DriveLetter,Size,Type
    }
    @{ success=$true; written=[bool]$Write; disk=$DiskNumber; image=$source.FullName;
       verified=$verified; readback_skipped=[bool]$SkipReadback; readback_sha256=$readbackHash;
       sha256=$actual; bytes=$source.Length } | ConvertTo-Json | Set-Content -LiteralPath $resultPath
} catch {
    @{ success=$false; error=$_.Exception.Message; bytes_written=$written;
       verified=$verified; readback_sha256=$readbackHash } | ConvertTo-Json | Set-Content -LiteralPath $resultPath
    throw
} finally {
    if ($null -ne $imageStream) { $imageStream.Dispose() }
    if ($null -ne $diskStream) { $diskStream.Dispose() }
    if ($null -ne $hash) { $hash.Dispose() }
    foreach ($handle in $volumeHandles) { $handle.Dispose() }
    Stop-Transcript
}
