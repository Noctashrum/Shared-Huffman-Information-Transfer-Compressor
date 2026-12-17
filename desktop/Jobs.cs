using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Threading;

namespace Studio {
    // One selection row can stand for an entire directory. The archive and
    // destination belong to the batch; a row never owns a separate output.
    internal sealed class Job {
        internal string Source;
        internal ulong Bytes,Files;
        internal bool Folder;
        internal uint Version;
        internal string Filename=>Path.GetFileName(Source);
        internal static string Local(string value) {
            if(string.IsNullOrWhiteSpace(value)||!Path.IsPathRooted(value)||value.StartsWith(@"\\"))
                throw new IOException("请选择本地磁盘上的文件或文件夹。");
            var full=Path.GetFullPath(value);
            if(full.StartsWith(@"\\") || full.IndexOf(':',2)>=0 || (!File.Exists(full)&&!Directory.Exists(full)))
                throw new IOException("无法读取文件。请检查路径和访问权限。");
            if(full.Length<=3)throw new IOException("请选择一个文件夹，不能直接使用磁盘根目录。");
            return full.TrimEnd('\\');
        }
        public static Job FromReport(string path,Report info)=>new Job {
            Source=path,Bytes=info.Bytes,Files=info.Files,Folder=info.Grouped!=0,Version=info.Version
        };
        public static Job Inspect(string path) {
            string source=Local(path);
            return FromReport(source,Engine.Run(Operation.Inspect,archive:source));
        }
        public static Job Read(string path,string exclude,CancellationToken token) {
            string source=Local(path);
            var file=new FileInfo(source);
            if(file.Exists)return new Job{Source=source,Files=1,Bytes=(ulong)file.Length};
            return FromReport(source,Engine.Run(Operation.Measure,new[]{source},exclude,cancel:token));
        }
    }

    internal sealed class Batch {
        public readonly bool Pack;
        public readonly List<Job> Items=new List<Job>();
        public Job Package;
        public string Directory,CustomName,Destination;
        public bool Skip,Reveal;
        public Report Result;
        public double Seconds;
        public Batch(bool pack){Pack=pack;}
        public bool Completed=>Destination!=null;
        public bool Empty=>Pack?Items.Count==0:Package==null;
        public bool Grouped=>Pack?Items.Count>1 || Items.Any(x=>x.Folder):Package?.Folder==true;
        public decimal Bytes=>Items.Sum(j=>(decimal)j.Bytes);
        public decimal FileCount=>Items.Sum(j=>(decimal)j.Files);
        public bool Ready=>!Completed && Items.Count>0 &&
            (Pack||Package!=null&&Package.Files==FileCount&&Package.Bytes==Bytes&&
             (Package.Folder || Items.Count==1&&!Items[0].Folder));
        public string Action=>Pack?"压缩":"解压";
        public string Title=>Pack?"压缩包名称":Grouped?"还原文件夹名称":"还原文件名";
        public string DefaultName{
            get {
                if(Empty)return "";
                if(Pack){
                    if(Items.Count==1)return Items[0].Filename;
                    string dir=Path.GetDirectoryName(Items[0].Source);
                    string parent=Path.GetFileName(dir);
                    return !string.IsNullOrEmpty(parent)&&Items.All(j=>string.Equals(
                        Path.GetDirectoryName(j.Source),dir,StringComparison.OrdinalIgnoreCase))?parent:"文件合集";
                }
                var name=Package.Filename;
                return name.EndsWith(".shit",StringComparison.OrdinalIgnoreCase)&&name.Length>5?
                    name.Substring(0,name.Length-5):name+(Grouped?"":"还原");
            }
        }
        public string Name=>string.IsNullOrWhiteSpace(CustomName)?DefaultName:CustomName;
        public string Folder=>Directory??(Empty?null:Path.GetDirectoryName(Pack?Items[0].Source:Package.Source));
        public string Fallback=>Pack?"原件所在文件夹":"压缩包所在文件夹";
        public void Clear(){
            Items.Clear();CustomName=null;Destination=null;Package=null;Result=default;Seconds=0;
        }
        public void Add(IEnumerable<Job> jobs){
            var known=new HashSet<string>(Items.Select(j=>j.Source),StringComparer.OrdinalIgnoreCase);
            var folders=new HashSet<string>(Items.Where(j=>j.Folder).Select(j=>j.Source),StringComparer.OrdinalIgnoreCase);
            var incoming=new List<Job>();
            foreach(var job in jobs) {
                if(!known.Add(job.Source))continue;
                incoming.Add(job);
                if(job.Folder)folders.Add(job.Source);
            }
            if(folders.Count!=0){
                foreach(string source in known){
                    for(string dir=Path.GetDirectoryName(source);dir!=null;dir=Path.GetDirectoryName(dir))
                        if(folders.Contains(dir))throw new IOException("已经选择整个文件夹，无需再单独添加其中的文件。");
                }
            }
            Items.AddRange(incoming);
        }
        public void Remove(Job job) {Items.Remove(job);if(Items.Count==0&&Pack)CustomName=null;}

        static string FileName(string name) {
            if (string.IsNullOrWhiteSpace(name)||name.IndexOfAny(Path.GetInvalidFileNameChars())>=0||
                name.EndsWith(".")||name.EndsWith(" ")||name.Length>255)
                throw new IOException("输出名称无效，请检查长度、特殊字符或末尾的空格和句点。");
            string stem=name.Split('.')[0].Trim().ToUpperInvariant();
            if(stem=="CON" || stem=="AUX" || stem=="NUL" || stem=="PRN" ||
               (stem.Length==4 && (stem.StartsWith("COM") || stem.StartsWith("LPT")) && char.IsDigit(stem[3])))
                throw new IOException("此名称为 Windows 保留名，请换一个名称。");
            return name;
        }
        public string PathFor() {
            string leaf=FileName(Name+(Pack?".shit":""));
            string dir=Folder;
            if(string.IsNullOrEmpty(dir)||dir.StartsWith(@"\\")||!System.IO.Directory.Exists(dir))
                throw new IOException("请指定可用的本地文件夹。");
            var path=Path.Combine(dir,leaf);
            bool folder=!Pack&&Grouped;
            string stem=folder?leaf:Path.GetFileNameWithoutExtension(leaf);
            string ext=folder?"":Path.GetExtension(leaf);
            for(int index=1;File.Exists(path)||System.IO.Directory.Exists(path);index++){
                if(Skip)throw new IOException("保存位置已有同名项目，请修改名称或选择自动重命名。");
                if(index>9999)throw new IOException("同名项目过多，请更换保存位置。");
                path=Path.Combine(dir,FileName(stem+" ("+index+")"+ext));
            }
            return path;
        }
        public Report Process(string destination,CancellationToken cancel,Action<Update> tick) =>
            Engine.Run(Pack?Operation.Compress:Operation.Extract,Items.Select(x=>x.Source).ToArray(),
                       Package?.Source,destination,cancel,tick);
    }

    internal static class Format {
        // The product calls its fixed 1024-byte unit 1 KB. Always retain the
        // precise byte length as a tooltip. Decimal TB has its SI meaning.
        static readonly string[] units={"B","KB","MB","GB","TB","PB","EB"};
        public static string Size(decimal bytes){
            if(bytes==1024)return "1 KB";
            if(bytes<1024)return bytes.ToString("N0",CultureInfo.InvariantCulture)+" B";
            int u=0;
            while(bytes>=1000m && u<units.Length-1){bytes/=1000m;u++;}
            return bytes.ToString("0.##",CultureInfo.InvariantCulture)+" "+units[u];
        }
        public static string Bytes(decimal n)=>n.ToString("N0",CultureInfo.InvariantCulture)+" 字节";
        public static string Compact(string path){
            if(string.IsNullOrEmpty(path)||path.Length<28)return path;
            var folder=Path.GetFileName(path);
            string start=Path.GetPathRoot(path);
            var parent=Path.GetDirectoryName(path);
            string last=string.IsNullOrEmpty(parent)?"":Path.GetFileName(parent);
            if(!string.IsNullOrEmpty(last)&&last.Length+folder.Length<20)folder=last+"\\"+folder;
            return start+"…\\"+folder;
        }
        public static string Reduction(decimal before,decimal after) {
            if(before==after)return "大小不变";
            if(before<after)return "增加 "+Bytes(after-before);
            // Truncate, never round a non-empty archive up to 100%.
            decimal percentage=(before-after)/before*100m;
            decimal scale=percentage<99.99m?100m:1000000000000m;
            decimal value=decimal.Truncate(percentage*scale)/scale;
            return "减小 "+(value==0?"<0.01":value.ToString("0.############",CultureInfo.InvariantCulture))+"%";
        }
        public static string ShortTime(double seconds) {
            if(seconds<1)return Math.Max(1,(int)(seconds*1000))+" ms";
            if(seconds<60)return seconds.ToString("0.0",CultureInfo.InvariantCulture)+" 秒";
            return ((int)seconds/60)+" 分 "+((int)seconds%60)+" 秒";
        }
    }
}
