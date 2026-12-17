using System;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Controls;
using System.Windows.Automation;

namespace Studio {
    internal class Checks {
        static byte[] Draw(FrameworkElement element,int width,int height) {
            element.Measure(new Size(width,height));
            element.Arrange(new Rect(0,0,width,height));element.UpdateLayout();
            var img=new RenderTargetBitmap(width,height,96,96,PixelFormats.Pbgra32);
            img.Render(element);
            var enc=new PngBitmapEncoder();enc.Frames.Add(BitmapFrame.Create(img));
            using (var stream=new MemoryStream()){enc.Save(stream);return stream.ToArray();}
        }
        static void Icon(string path){
            using(var writer=new BinaryWriter(File.Create(path))){
                var data=Draw(Art.Mark(128),128,128);
                writer.Write((short)0);writer.Write((short)1);writer.Write((short)1);
                writer.Write((byte)128);writer.Write((byte)128);writer.Write((short)0);
                writer.Write((short)1);writer.Write((short)32);writer.Write(data.Length);writer.Write(22);writer.Write(data);
            }
        }
        static void Check(bool yes,string name){
            if(!yes)throw new Exception(name);
            Console.WriteLine("PASS "+name);
        }
        static Button Find(DependencyObject item,string label){
            if(item is Button btn && AutomationProperties.GetName(item)==label)return btn;
            for(int i=0;i<VisualTreeHelper.GetChildrenCount(item);++i){
                var b=Find(VisualTreeHelper.GetChild(item,i),label);
                if(b!=null)return b;
            }
            return null;
        }
        static async Task Test(string root){
            var w=new Shell();
            var output=Path.Combine(root,"build");
            void Shot(string name,int width=926,int height=596){
                var content=(FrameworkElement)w.Content;
                File.WriteAllBytes(Path.Combine(output,"v2-"+name+".png"),Draw(content,width,height));
            }
            async Task Click(string label){
                Draw((FrameworkElement)w.Content,926,596);
                var button=Find((FrameworkElement)w.Content,label);
                if(button==null||!button.IsEnabled)throw new Exception("Missing button "+label);
                button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                while(w.Busy)await Task.Delay(5);
            }
            Shot("pack");
            Shot("small",766,526);
            w.night=true;w.Switch(true);Shot("night");
            await Click("解压");Shot("unpack-night");
            w.night=false;w.Switch(false);Shot("unpack");
            var path=Path.Combine(output,"发布文件");
            if(Directory.Exists(path)||File.Exists(path))path+=" "+Guid.NewGuid();
            var temp=Directory.CreateDirectory(path).FullName;
            string FileAt(string leaf)=>Path.Combine(temp,leaf);
            try{
                var a=FileAt("季度简报.txt");
                var b=FileAt("附件.bin");
                var wrong=FileAt("顺序错误.bin");
                File.WriteAllText(a,"BANANA");File.WriteAllText(b,"XYZYZY");File.WriteAllText(wrong,"XYYZYZ");
                w.Switch(true);await w.AddFiles(new[]{a,b,a});
                Check(w.current.Items.Count==2,"deduplicate queue");
                w.current.CustomName="测试资料";
                w.Switch(true);
                await Click("开始压缩");
                var archive=w.current.Destination;
                Check(w.current.Completed&&new FileInfo(archive).Length==1024&&
                    Directory.GetFiles(temp,"*.shit").Length==1&&w.current.Result.Files==2&&w.current.Result.Frames==1,
                    "two inputs form one 1024-byte archive and share one Huffman frame");
                await Click("解压此包");
                Check(!w.current.Pack&&w.current.Ready&&w.current.Grouped,"transfer whole batch to extraction");
                await Click("开始解压");
                var restored=w.current.Destination;
                Check(Directory.Exists(restored)&&File.ReadAllText(Path.Combine(restored,Path.GetFileName(a)))=="BANANA"
                    &&File.ReadAllText(Path.Combine(restored,Path.GetFileName(b)))=="XYZYZY","atomic group output");
                await Click("继续解压");
                await w.AddFiles(new[]{archive});
                Check(!w.current.Ready,"collection requires references");
                await w.AddFiles(new[]{b});
                Check(!w.current.Ready,"missing reference keeps start disabled");
                await w.AddFiles(new[]{a});
                Check(w.current.Ready,"reference order independent");
                w.current.Skip=true;
                await w.Execute();
                Check(!w.current.Completed&&Directory.Exists(restored),"preserve existing destination");
                w.current.Skip=false;w.Clear();

                w.Switch(true);w.Clear();
                await w.AddFiles(new[]{a});
                w.current.CustomName="单文件";
                await w.Execute();
                var single=w.current.Destination;
                Check(w.current.Result.Grouped==0&&new FileInfo(single).Length==1024,"single file");
                w.Switch(false);
                await w.AddFiles(new[]{single});
                await w.AddFiles(new[]{wrong});
                await w.Execute();
                Check(!w.current.Completed&&!File.Exists(FileAt("单文件"))&&!Directory.GetFileSystemEntries(temp,".shit-*").Any(),
                    "mismatched reference leaves no output");
                await w.AddFiles(new[]{b});
                await Click("开始解压");
                Check(File.ReadAllText(w.current.Destination)=="BANANA"&&File.ReadAllText(b)=="XYZYZY","GUI cross-restore v2");
                w.Clear();w.current.Directory=temp;
                await w.AddFiles(new[]{Path.Combine(root,"examples","banana.shit"),b});
                await w.Execute();
                Check(w.current.Result.Version==1&&File.ReadAllText(w.current.Destination)=="BANANA","GUI cross-restore v1");
                w.Clear();

                w.Switch(true);w.Clear();
                w.current.Directory=temp;
                await w.AddFiles(new[]{Path.Combine(root,"src"),Path.Combine(root,"desktop"),
                    Path.Combine(root,"art"),Path.Combine(root,"Makefile")});
                w.current.CustomName="SHIT 源代码";w.Switch(true);
                Check(w.current.Grouped&&w.current.FileCount>10,"recursive folders with ordinary files");
                Shot("queue");Shot("small-queue",766,526);
                w.night=true;w.Switch(true);Shot("queue-night");
                w.night=false;w.Switch(true);
                var pending=w.Execute();
                Shot("progress");
                await pending;
                Check(w.current.Completed&&w.current.Result.Files==w.current.FileCount&&
                    new FileInfo(w.current.Destination).Length==1024,"recursive batch publishes one packet");
                Shot("results");
                var bundle=w.current.Destination;
                await Click("解压此包");
                Shot("ready");
                await Click("清空原件");
                Shot("references");
                Check(!w.current.Ready&&w.current.Package.Source==bundle,"can replace the original set");
                Check(Format.Size(100000000000000m)=="100 TB"&&
                    Format.Reduction(100000000000000m,1024)=="减小 99.999999998976%","decimal 100 TB display");
                using(var token=new CancellationTokenSource()){
                    var target=FileAt("已取消");
                    try{
                        await Task.Run(()=>Engine.Run(Operation.Extract,new[]{b,a},archive,target,token.Token,
                            update=>{if(update.Phase==4)token.Cancel();}));
                        throw new Exception("expected cancellation");
                    }catch(OperationCanceledException){}
                    Check(!Directory.Exists(target)&&!Directory.GetFileSystemEntries(temp,".shit-*").Any(),
                        "late cancellation cleans staged directory");
                }
            }finally{
                if(Path.GetDirectoryName(Path.GetFullPath(temp))!=Path.GetFullPath(output))
                    throw new IOException("unexpected test output location");
                Directory.Delete(temp,true);
            }
        }
        [STAThread] static int Main(string[] args){
            if(args[0]=="icon"){Icon(args[1]);return 0;}
            var app=new Application{ShutdownMode=ShutdownMode.OnExplicitShutdown};
            app.Startup+=async(_,__)=>{
                try{await Test(args[1]);app.Shutdown(0);}
                catch(Exception ex){Console.Error.WriteLine(ex.ToString());app.Shutdown(1);}
            };
            return app.Run();
        }
    }
}
