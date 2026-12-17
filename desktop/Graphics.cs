using System;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Data;
using System.Windows.Interop;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Shapes;

namespace Studio {
    internal static class Art {
        static readonly Dictionary<string,string> paths=new Dictionary<string,string>{
            ["compress"]="M3 8h18v12H3z M2 4h20v4H2z M9 12h6",
            ["extract"]="M3 14v6h18v-6 M2 14h6l2 3h4l2-3h6 M12 11V2 M8 6l4-4 4 4",
            ["sun"]="M16 12a4 4 0 1 0-8 0 4 4 0 1 0 8 0 M12 2v2 M12 20v2 M2 12h2 M20 12h2 M4.8 4.8l1.4 1.4 M17.8 17.8l1.4 1.4 M4.8 19.2l1.4-1.4 M17.8 6.2l1.4-1.4",
            ["moon"]="M21 14.5A9.5 9.5 0 1 1 9.5 3 8.6 8.6 0 0 0 21 14.5z",
            ["plus"]="M5 12h14 M12 5v14",
            ["dir"]="M2.5 18V6q0-2 2-2h5l2.5 3h7.5q2 0 2 2v9q0 2-2 2h-15q-2 0-2-2z",
            ["folder"]="M2 18V6q0-2 2-2h6l2 3h7q2 0 2 2v1 M2 19l3-8h18l-3 9H4q-2 0-2-2",
            ["arrow"]="M4 12h16 M14 6l6 6-6 6",
            ["chevron"]="M6 9l6 6 6-6",
            ["file"]="M5 20V4q0-2 2-2h7l6 6v12q0 2-2 2H7q-2 0-2-2 M14 2v6h6 M9 13h7 M9 17h5",
            ["tick"]="M4 12l5 5L20 6",
            ["info"]="M22 12A10 10 0 1 1 2 12a10 10 0 1 1 20 0 M12 11v6 M12 7v.2",
            ["link"]="M9 15l6-6 M8 9l-4 4a5 5 0 0 0 7 7l4-4 M9 8l4-4a5 5 0 0 1 7 7l-4 4",
            ["trash"]="M3 6h18 M9 6V3h6v3 M5 6l1 15h12l1-15 M10 10v7 M14 10v7",
            ["min"]="M4 12h16",
            ["max"]="M5 5h14v14H5z",
            ["restore"]="M5 8h11v11H5z M8 5h11v11",
            ["close"]="M5 5l14 14 M5 19L19 5",
            ["retry"]="M20 5v5h-5 M20 10a8.6 8.6 0 1 0 0 6",
            ["alert"]="M22 12A10 10 0 1 1 2 12a10 10 0 1 1 20 0 M12 7v6 M12 17v.2",
            ["copy"]="M9 9h12v12H9z M15 5V3H3v12h2",
        };
        public static SolidColorBrush Ink(string value) {
            var b=new SolidColorBrush((Color)ColorConverter.ConvertFromString(value));b.Freeze();return b;
        }
        public static Viewbox Icon(string name,double size=18,Brush color=null) {
            var c=new Canvas{Width=24,Height=24};
            var p=new Path {Data=Geometry.Parse(paths[name]), Stroke=color,
                StrokeThickness=name=="tick"?2.5:1.75,StrokeLineJoin=PenLineJoin.Round,
                StrokeStartLineCap=PenLineCap.Round,StrokeEndLineCap=PenLineCap.Round};
            if(color==null)p.SetBinding(Path.StrokeProperty,new Binding("Foreground"){
                RelativeSource=new RelativeSource(RelativeSourceMode.FindAncestor,typeof(Button),1)});
            c.Children.Add(p);
            return new Viewbox{Width=size,Height=size,Child=c,VerticalAlignment=VerticalAlignment.Center};
        }
        static BitmapSource Load(string name) {
            var bmp=new BitmapImage();
            using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream(name+".png")){
                bmp.BeginInit();bmp.CacheOption=BitmapCacheOption.OnLoad;
                bmp.StreamSource=stream;bmp.EndInit();bmp.Freeze();
            }
            return bmp;
        }
        static readonly BitmapSource bundle=Load("bundle");
        static readonly BitmapSource open=Load("open");
        static Image ImageOf(BitmapSource source,double size){
            var img=new Image{Source=source,Width=size,Stretch=Stretch.Uniform,
                HorizontalAlignment=HorizontalAlignment.Center,VerticalAlignment=VerticalAlignment.Center};
            RenderOptions.SetBitmapScalingMode(img,BitmapScalingMode.HighQuality);
            return img;
        }
        public static Image Product(bool pack,double size)=>ImageOf(pack?bundle:open,size);
        public static Image Mark(double size)=>Product(true,size);
        [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
        struct FileInfo {
            public IntPtr hIcon;
            public int index;
            public uint attributes;
            [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)]public string display;
            [MarshalAs(UnmanagedType.ByValTStr,SizeConst=80)]public string type;
        }
        [DllImport("shell32.dll",CharSet=CharSet.Unicode)]
        static extern IntPtr SHGetFileInfo(string path,uint attributes,out FileInfo info,uint size,uint flags);
        [DllImport("user32.dll")]static extern bool DestroyIcon(IntPtr icon);
        static readonly Dictionary<string,BitmapSource> thumbnails=new Dictionary<string,BitmapSource>(StringComparer.OrdinalIgnoreCase);
        public static Image FileIcon(string file,double size){
            var ext=System.IO.Path.GetExtension(file);
            if(string.Equals(ext,".shit",StringComparison.OrdinalIgnoreCase))return Mark(size+4);
            if(!thumbnails.TryGetValue(ext,out var src)){
                // Read the registered icon for the extension, never execute or preview the file.
                SHGetFileInfo("file"+ext,128,out var info,(uint)Marshal.SizeOf(typeof(FileInfo)),0x100|0x10);
                if(info.hIcon!=IntPtr.Zero){
                    try {src=Imaging.CreateBitmapSourceFromHIcon(info.hIcon,Int32Rect.Empty,BitmapSizeOptions.FromEmptyOptions());src.Freeze();}
                    finally{DestroyIcon(info.hIcon);}
                } else src=bundle;
                if(thumbnails.Count<128)thumbnails[ext]=src;
            }
            return ImageOf(src,size);
        }
    }
}
