using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace Studio {
    internal enum Operation : uint { Compress=1, Extract=2, Inspect=3, Measure=4 }
    internal struct Update {
        public uint Phase;
        public ulong Done, Total;
        public double Fraction {
            get {
                double f=Total==0 ? 0 : Math.Min(1,Done/(double)Total);
                return Phase==4 ? 1 : Phase==2 ? f*.5 : f;
            }
        }
    }
    [StructLayout(LayoutKind.Sequential, Pack=8)]
    internal struct Report {
        public uint Version, Workers;
        public ulong Bytes, Frames, Reused, Predicted;
        [MarshalAs(UnmanagedType.ByValArray,SizeConst=32)] public byte[] Digest;
        public ulong Files;
        public uint Grouped,Reserved;
    }
    internal sealed class Failure : Exception {
        public readonly int Code;
        public Failure(int code,string message) : base(message) {Code=code;}
    }
    internal static class Engine {
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate int Progress(uint phase,ulong done,ulong total,IntPtr context);
        [DefaultDllImportSearchPaths(DllImportSearchPath.AssemblyDirectory | DllImportSearchPath.System32)]
        [DllImport("shitcore.dll",EntryPoint="ShitRunMany",ExactSpelling=true,CharSet=CharSet.Unicode,
            CallingConvention=CallingConvention.Cdecl)]
        static extern int RunNative(Operation action,
            [In,MarshalAs(UnmanagedType.LPArray,ArraySubType=UnmanagedType.LPWStr,SizeParamIndex=2)] string[] paths,
            uint count,string archive,string output,
            Progress progress,IntPtr context,out Report report,StringBuilder error,uint capacity);

        // Invoke from a task. Never throw or access controls from inside the
        // native callback. Cancellation remains live even on throttled frames.
        public static Report Run(Operation action,string[] paths=null,string archive=null,string output=null,
                                 CancellationToken cancel=default,Action<Update> notify=null) {
            var timer=Stopwatch.StartNew();
            long last=-80;
            uint prev=0;
            Exception callbackFailure=null;
            Progress progress=(phase,done,total,context)=>{
                if(cancel.IsCancellationRequested)return 0;
                if(notify!=null && (prev!=phase || done==total || timer.ElapsedMilliseconds-last>=65)){
                    last=timer.ElapsedMilliseconds;
                    prev=phase;
                    try { notify(new Update{Phase=phase,Done=done,Total=total}); }
                    catch(Exception e){callbackFailure=e;return 0;}
                }
                return cancel.IsCancellationRequested?0:1;
            };
            var error=new StringBuilder(1024);
            Report report;
            int code;
            try {
                code=RunNative(action,paths,(uint)(paths?.Length??0),archive,output,
                    progress,IntPtr.Zero,out report,error,(uint)error.Capacity);
            } catch(Exception e) when(e is DllNotFoundException || e is EntryPointNotFoundException || e is BadImageFormatException) {
                throw new Failure(5,"核心组件缺失或版本不匹配。请重新解压完整的 Windows x64 安装包。");
            }
            GC.KeepAlive(progress);
            if(callbackFailure!=null)throw new Failure(5,"进度回调中断。");
            if(code==6)throw new OperationCanceledException(cancel);
            if(code!=0)throw new Failure(code,error.Length>0?error.ToString():"操作失败，请检查文件与保存位置。");
            return report;
        }
    }
}
