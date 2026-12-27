Add-Type @"
using System;using System.Runtime.InteropServices;
public class T{[DllImport("kernel32")]public static extern IntPtr OpenThread(int a,bool b,int c);
[DllImport("kernel32",CharSet=CharSet.Unicode)]public static extern int GetThreadDescription(IntPtr h,out IntPtr s);
[DllImport("ntdll")]public static extern int NtQueryInformationThread(IntPtr h,int c,out IntPtr p,int n,IntPtr r);}
"@
$p=Get-Process nhl2k5;$a=@{};$p.Threads|%{$a[$_.Id]=$_.TotalProcessorTime.TotalSeconds};Start-Sleep 5;$p.Refresh()
$m=$p.Modules
$p.Threads|%{$d=$_.TotalProcessorTime.TotalSeconds-$a[$_.Id];if($d -gt .15){$h=[T]::OpenThread(0x40,$false,$_.Id);$s=[IntPtr]::Zero;[void][T]::GetThreadDescription($h,[ref]$s);$st=[IntPtr]::Zero;[void][T]::NtQueryInformationThread($h,9,[ref]$st,8,[IntPtr]::Zero);$mm=$m|?{$st.ToInt64() -ge $_.BaseAddress.ToInt64() -and $st.ToInt64() -lt $_.BaseAddress.ToInt64()+$_.ModuleMemorySize};"{0} {1:p0} {2} start {3}+{4:X} prio {5}" -f $_.Id,($d/5),[Runtime.InteropServices.Marshal]::PtrToStringUni($s),$mm.ModuleName,($st.ToInt64()-$mm.BaseAddress.ToInt64()),$_.PriorityLevel}}
