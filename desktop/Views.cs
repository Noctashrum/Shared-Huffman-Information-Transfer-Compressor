using System;
using System.Diagnostics;
using System.IO;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using Fs=System.IO.Path;

namespace Studio {
    internal partial class Shell {
        TextBlock progressStage,progressValue,progressSpeed,progressBytes;
        Border bar,rail;
        Button cancelButton;
        readonly Stopwatch clock=new Stopwatch();
        double fraction;
        void Reveal(string file){
            if(!File.Exists(file)&&!Directory.Exists(file))throw new IOException("文件或文件夹已移动或删除。");
            Process.Start(new ProcessStartInfo(Fs.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"explorer.exe"),
                "/select,\""+file+"\""){UseShellExecute=false});
        }
        void Stop(){
            if(loading!=null){loading.Cancel();return;}
            if(cts==null||cts.IsCancellationRequested)return;
            cts.Cancel();
            cancelButton.IsEnabled=false;
            progressStage.Text="正在取消…";
        }
        void ApplyProgress(Update tick,CancellationTokenSource owner){
            if(cts!=owner||owner.IsCancellationRequested)return;
            if(tick.Phase==5){
                progressStage.Text="正在整理文件";
                if(tick.Done>0)progressBytes.Text="已读取 "+tick.Done.ToString("N0")+" 项";
                return;
            }
            if(tick.Phase>=6){
                progressStage.Text=tick.Phase==6?"正在读取原件":tick.Phase==7?"正在写入文件":"正在创建目录";
                progressBytes.Text=tick.Done.ToString("N0")+" / "+tick.Total.ToString("N0")+" 项";
                // Show the current operation's exact count. A file-count
                // fraction cannot be mixed with byte-based completion.
                progressValue.Text=tick.Total==0?"":Math.Floor(tick.Fraction*100)+"%";
                bar.Width=rail.ActualWidth*tick.Fraction;
                progressSpeed.Text="";
                return;
            }
            double f=tick.Fraction;
            if(current.Package?.Version==1&&tick.Phase==3)f=.5+.5*f;
            fraction=Math.Max(fraction,f);
            bar.Width=rail.ActualWidth*fraction;
            progressStage.Text=tick.Phase==4?"正在保存":tick.Phase==2?"正在读取原文件":"正在"+current.Action;
            progressValue.Text=Math.Floor(fraction*100)+"%";
            progressBytes.Text=Format.Size(tick.Done)+"  /  "+Format.Size(tick.Total);
            double elapsed=clock.Elapsed.TotalSeconds;
            progressSpeed.Text=elapsed>.2 ? Format.Size((decimal)tick.Total*(decimal)fraction/(decimal)elapsed)+"/s":"";
        }
        internal async Task Execute(){
            if(Busy||!current.Ready)return;
            var batch=current;
            using(var token=new CancellationTokenSource()){
                cts=token;warning=null;fraction=0;
                try{
                    var path=batch.PathFor();
                    Render();
                    var progress=new Progress<Update>(tick=>ApplyProgress(tick,token));
                    clock.Restart();
                    batch.Result=await Task.Run(()=>batch.Process(path,token.Token,((IProgress<Update>)progress).Report));
                    batch.Destination=path;
                }catch(OperationCanceledException){warning="已取消，未保存输出。";}
                 catch(Exception ex){warning=ex.Message;}
                 finally{
                    clock.Stop();batch.Seconds=clock.Elapsed.TotalSeconds;
                    cts=null;
                    Render();
                }
                if(batch.Completed&&batch.Reveal){
                    try{Reveal(batch.Destination);}catch(Exception ex){Alert(ex.Message);}
                }
            }
        }
        void ProgressView(){
            var file=Brief(current.Name+(current.Pack?".shit":""),15,"Ink",true);
            progressStage=T("正在"+current.Action,18,"Ink",true);
            progressValue=T("0%",19,"Ink",true);
            progressSpeed=T("",13,"Sub");progressBytes=T("",13,"Sub");
            bar=Box(null,"Accent",0,3);bar.Width=0;bar.HorizontalAlignment=HorizontalAlignment.Left;
            rail=Box(bar,"Track",0,3);rail.Height=6;rail.ClipToBounds=true;
            var track=rail;var fill=bar;
            track.SizeChanged+=(_,__)=>fill.Width=track.ActualWidth*fraction;
            var display=Col(Art.Product(current.Pack,118),Space(Pair(progressStage,progressValue),0,24),
                Space(file,0,11),Space(rail,0,20),Space(Pair(progressBytes,progressSpeed),0,13));
            display.MaxWidth=480;display.VerticalAlignment=VerticalAlignment.Center;
            surface.Child=Dock(null,Space(display,38,0,38),messageBox);
            cancelButton=ButtonOf("取消"+current.Action,"",Stop,"",43);
            var info=Col(T("任务详情",16,"Ink",true),Space(Pair(T("文件数量",13,"Sub"),
                T(current.FileCount.ToString("N0")+" 个",14,"Ink",true)),0,22),
                Space(Pair(T("文件总大小",13,"Sub"),T(Format.Size(current.Bytes),14,"Ink",true)),0,16),
                Space(Line(),0,21,0,18),T("保存位置",13,"Sub"),Space(T(current.Folder,14),0,7),
                Space(T("取消后将清理临时文件，原件不受影响。",13,"Sub"),0,21));
            settings.Child=Space(Dock(null,info,cancelButton),23,25,23,24);
        }
        void LoadCompleted(){
            if(!extract.Completed&&!extract.Empty){Switch(false);return;}
            extract.Clear();
            extract.Package=Job.FromReport(compress.Destination,compress.Result);
            extract.Add(compress.Items);
            Switch(false);
        }
        void CompletedView(){
            var batch=current;
            bool pack=batch.Pack;
            var result=batch.Result;
            var dest=batch.Destination;
            var title=Row(Art.Icon("tick",21,B("Green")),Space(T(batch.Action+"完成",20,"Ink",true),9));
            var file=Brief(Fs.GetFileName(dest),15,"Sub");file.TextAlignment=TextAlignment.Center;file.ToolTip=dest;
            string original=Format.Size(result.Bytes);
            var sizes=Row(T(pack?original:"1 KB",25,"Ink",true),
                Space(Art.Icon("arrow",20,B("Quiet")),18,0,18),T(pack?"1 KB":original,25,"Ink",true));
            string summary=pack?Format.Reduction(result.Bytes,1024):
                result.Grouped==1?"已还原 "+result.Files.ToString("N0")+" 个文件":"文件已还原";
            var left=Col(Art.Product(pack,126),Space(Center(title),0,12),Space(file,0,11),
                Space(Center(sizes),0,25),Space(Center(T(summary,14,"Sub")),0,6));
            left.VerticalAlignment=VerticalAlignment.Center;
            surface.Child=Dock(null,Space(left,28,0,28,20),messageBox);
            var details=Col(T("任务详情",16,"Ink",true));
            void Detail(string key,string value,string exact=null){
                var text=T(value,14,"Ink",true);text.ToolTip=exact;
                details.Children.Add(Space(Pair(T(key,13,"Sub"),text),0,14));
            }
            Detail("文件数量",result.Files.ToString("N0")+" 个");
            Detail(pack?"原始大小":"压缩包大小",pack?original:"1 KB",Format.Bytes(pack?result.Bytes:1024));
            Detail(pack?"压缩包大小":"解压后大小",pack?"1 KB":original,Format.Bytes(pack?1024:result.Bytes));
            Detail("用时",Format.ShortTime(batch.Seconds));
            details.Children.Add(Space(Line(),0,19,0,16));
            details.Children.Add(T("保存位置",13,"Sub"));
            var location=Brief(Format.Compact(Fs.GetDirectoryName(dest)));
            location.ToolTip=Fs.GetDirectoryName(dest);
            details.Children.Add(Space(location,0,7));
            if(pack)details.Children.Add(Space(T("请保留全部原件，解压时需要。",13,"Sub"),0,15));
            var actions=Col();
            if(pack&&(extract.Empty||extract.Completed))
                actions.Children.Add(Space(ButtonOf("解压此包","extract",LoadCompleted,"plain",35),0,0,0,6));
            actions.Children.Add(ButtonOf("在文件夹中显示","folder",()=>Reveal(dest),"",40));
            actions.Children.Add(Space(ButtonOf("继续"+batch.Action,"plus",Clear,"solid",42),0,9));
            var info=new ScrollViewer{Content=details,Focusable=false,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,
                HorizontalScrollBarVisibility=ScrollBarVisibility.Disabled};
            settings.Child=Space(Dock(null,info,actions),23,25,23,24);
        }
    }
}
