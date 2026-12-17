using System;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Interop;

namespace Studio {
    // Modern Windows folder picker (IFileOpenDialog with FOS_PICKFOLDERS).
    internal static class FolderPicker {
        [ComImport,Guid("DC1C5A9C-E88A-4DDE-A5A1-60F82A20AEF7")]
        class FileOpenDialog {}
        [ComImport,InterfaceType(ComInterfaceType.InterfaceIsIUnknown),Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE")]
        interface IShellItem {
            void BindToHandler();void GetParent();
            void GetDisplayName(uint mode,[MarshalAs(UnmanagedType.LPWStr)]out string path);
        }
        [ComImport,InterfaceType(ComInterfaceType.InterfaceIsIUnknown),Guid("42F85136-DB7E-439C-85F1-E4075D135FC8")]
        interface IFileDialog {
            [PreserveSig]int Show(IntPtr owner);
            void SetFileTypes();void SetFileTypeIndex();void GetFileTypeIndex();void Advise();void Unadvise();
            void SetOptions(uint options);void GetOptions(out uint options);
            void SetDefaultFolder();void SetFolder();void GetFolder();void GetCurrentSelection();
            void SetFileName();void GetFileName();
            void SetTitle([MarshalAs(UnmanagedType.LPWStr)]string title);
            void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)]string label);
            void SetFileNameLabel();void GetResult(out IShellItem item);
        }
        public static string Choose(Window owner,string title) {
            var dialog=(IFileDialog)new FileOpenDialog();
            try {
                dialog.GetOptions(out var opts);
                dialog.SetOptions(opts|0x20|0x40|0x800|0x2000000);
                dialog.SetTitle(title);dialog.SetOkButtonLabel("选择文件夹");
                int hr=dialog.Show(new WindowInteropHelper(owner).Handle);
                if(hr==unchecked((int)0x800704C7))return null;
                Marshal.ThrowExceptionForHR(hr);
                dialog.GetResult(out var result);
                try {
                    result.GetDisplayName(0x80058000,out var path);
                    if(path.StartsWith(@"\\"))throw new System.IO.IOException("请选择本地文件夹。");
                    return path;
                } finally{Marshal.ReleaseComObject(result);}
            } finally{Marshal.ReleaseComObject(dialog);}
        }
    }
}
