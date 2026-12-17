using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using Microsoft.Win32;
using Fs=System.IO.Path;

namespace Studio {
    internal partial class Shell {
        static bool IsArchive(string file)=>file.EndsWith(".shit",StringComparison.OrdinalIgnoreCase)&&!Directory.Exists(file);
        void Browse(){
            if(Busy)return;
            bool archive=!current.Pack&&(current.Empty||current.Completed);
            var dlg=new OpenFileDialog {Title=archive?"打开压缩包":current.Pack?"添加文件":"选择原文件",
                Multiselect=!archive&&(current.Pack||current.Grouped),CheckFileExists=true,
                Filter=archive?"SHIT 压缩包|*.shit|所有文件|*.*":"所有文件|*.*"};
            if(dlg.ShowDialog(this)==true)_=AddFiles(dlg.FileNames);
        }
        void BrowseFolder(){
            if(Busy)return;
            string dir=FolderPicker.Choose(this,current.Pack?"添加文件夹":"选择原文件夹");
            if(dir!=null)_=AddFiles(new[]{dir});
        }
        void ChooseFolder(){
            if(Busy)return;
            var dir=FolderPicker.Choose(this,"选择保存位置");
            if(dir!=null){current.Directory=dir;warning=null;Render();}
        }
        internal async Task AddFiles(string[] paths){
            if(Busy || paths==null || paths.Length==0)return;
            var batch=current;
            bool open=!batch.Pack&&(batch.Empty||batch.Completed);
            using(var token=new CancellationTokenSource()){
                try{
                    loading=token;
                    Alert(null);
                    if(paths.Length>10 || paths.Any(Directory.Exists)){
                        var stop=ButtonOf("取消","",()=>token.Cancel(),"",34);
                        surface.Child=Center(Col(Center(T("正在读取文件列表…",15)),
                            Space(Center(stop),0,17)));
                        settings.IsEnabled=false;
                    }
                    Job package=batch.Package;
                    var incoming=new List<Job>();
                    await Task.Run(()=>{
                        var inputs=paths.AsEnumerable();
                        if(open){
                            string file=paths.FirstOrDefault(IsArchive)??paths[0];
                            package=Job.Inspect(file);
                            inputs=paths.Where(p=>!p.Equals(file,StringComparison.OrdinalIgnoreCase));
                        }
                        foreach(var path in inputs.Distinct(StringComparer.OrdinalIgnoreCase)){
                            token.Token.ThrowIfCancellationRequested();
                            var job=Job.Read(path,package?.Source,token.Token);
                            if(!batch.Pack&&!package.Folder){
                                if(job.Folder||incoming.Count!=0)
                                    throw new IOException("此压缩包只需要选择一个原文件。");
                                if(job.Bytes!=package.Bytes)
                                    throw new IOException("大小不匹配。请选择大小为 "+Format.Bytes(package.Bytes)+" 的原文件。");
                            }
                            incoming.Add(job);
                        }
                    });
                    token.Token.ThrowIfCancellationRequested();
                    if(batch.Completed||open)batch.Clear();
                    if(open)batch.Package=package;
                    if(!batch.Pack&&!package.Folder)batch.Items.Clear();
                    int before=batch.Items.Count;
                    batch.Add(incoming);
                    if(incoming.Count>0&&batch.Items.Count==before)warning="这些项目已在列表中。";
                }catch(OperationCanceledException){warning="已取消添加。";}
                 catch(Exception ex){warning=ex.Message;}
                finally{loading=null;Render();}
            }
        }
        internal void Clear(){if(Busy)return;current.Clear();warning=null;Render();}
        void Remove(Job job){
            if(Busy)return;
            current.Remove(job);warning=null;Render();
        }
        UIElement EmptyView(){
            var pack=current.Pack;
            var artwork=Art.Product(pack,166);
            var heading=Center(T(pack?"拖入文件或文件夹":"拖入要解压的压缩包",20,"Ink",true));
            var line=Center(T(pack?"无论多少文件，压缩包始终为 1 KB":"支持 .shit 文件，解压时需要原件",13,"Sub"));
            var add=ButtonOf(pack?"添加文件":"打开压缩包",pack?"plus":"folder",Browse,"solid",40,17);
            add.FontSize=14;add.ToolTip="Ctrl + O";
            var actions=Row(add);
            if(pack){
                var folder=ButtonOf("添加文件夹","dir",BrowseFolder,"",40,17);
                folder.FontSize=14;folder.ToolTip="Ctrl + Shift + O";
                actions.Children.Add(Space(folder,10));
            }
            var center=Center(Col(artwork,Space(heading,0,13),Space(line,0,8),Space(Center(actions),0,23)));
            var pad=new Grid{Background=B("Paper")};
            pad.Children.Add(Space(center,0,0,0,15));
            pad.DragEnter+=(_,__)=>pad.Background=B("Warning");
            pad.DragLeave+=(_,__)=>pad.Background=B("Paper");
            return pad;
        }

        // Delay row visuals and Shell icon lookups until they enter the viewport.
        sealed class Entries:ListBox {
            internal Func<Job,UIElement> RowFor;
            protected override void PrepareContainerForItemOverride(DependencyObject element,object item){
                base.PrepareContainerForItemOverride(element,item);
                ((ListBoxItem)element).Content=RowFor((Job)item);
            }
        }
        UIElement Entry(Job job,bool archive=false){
            FrameworkElement art=archive?Art.Mark(40):job.Folder?Art.Icon("dir",31,B("FocusColor")):Art.FileIcon(job.Source,32);
            art.HorizontalAlignment=HorizontalAlignment.Left;
            var name=Brief(job.Filename,14,"Ink",true);
            var path=Fs.GetDirectoryName(job.Source);
            var sub=Brief(archive?job.Files.ToString("N0")+" 个文件    ·    "+Format.Size(job.Bytes):
                job.Folder?job.Files.ToString("N0")+" 个文件    ·    "+path:path,12,"Sub");
            name.ToolTip=sub.ToolTip=job.Source;
            var size=T(archive?"1 KB":Format.Size(job.Bytes),13,"Sub");
            size.ToolTip=Format.Bytes(archive?1024:job.Bytes);
            var remove=IconBtn(archive?"移除压缩包":"移除 "+job.Filename,"close",()=>{
                if(archive)Clear();else Remove(job);
            });
            var layout=Pair(Space(Col(name,Space(sub,0,4)),48,0,12),Row(size,Space(remove,11)));
            layout.Children.Add(art);
            return Col(Space(layout,23,16,13,16),Space(Line(),23,0,22));
        }
        UIElement QueueView(){
            var jobs=current.Items;
            var pack=current.Pack;
            var buttons=Row();
            if(pack||current.Grouped||jobs.Count>0){
                buttons.Children.Add(ButtonOf(pack?"添加文件":current.Grouped?"添加原文件":"更换原文件","plus",Browse,"",33,10));
                if(pack||current.Grouped)buttons.Children.Add(Space(ButtonOf("文件夹","dir",BrowseFolder,"",33,10),7));
                if(pack)buttons.Children.Add(Space(IconBtn("清空列表","trash",Clear),5));
                else if(jobs.Count>0&&current.Grouped)buttons.Children.Add(Space(IconBtn("清空原件","trash",()=>{
                    jobs.Clear();warning=null;Render();}),5));
            }
            var title=Brief(pack?"待压缩文件":"原文件",15,"Ink",true);
            var header=Col();
            if(!pack)header.Children.Add(Entry(current.Package,true));
            if(!pack&&jobs.Count==0){
                var msg=current.Grouped?"拖入原文件夹或全部原文件":"拖入对应的原文件";
                var tip=Center(T(msg,16,"Ink",true));
                var detail=Center(T("需要 "+current.Package.Files.ToString("N0")+" 个文件，共 "+Format.Size(current.Package.Bytes),13,"Sub"));
                var choices=Row();
                if (current.Grouped)choices.Children.Add(Space(ButtonOf("选择文件夹","dir",BrowseFolder,"solid",37),0,0,9));
                choices.Children.Add(ButtonOf("选择原文件","link",Browse,current.Grouped?"":"solid",37));
                return Dock(header,Center(Col(tip,Space(detail,0,8),Space(Center(choices),0,19))));
            }
            header.Children.Add(Space(Pair(title,buttons),24,pack?18:14,17,14));
            header.Children.Add(Line());
            // WPF may still arrange a detached virtualized panel on the next
            // dispatcher tick. Its item indices must remain valid until then.
            var list=new Entries{RowFor=j=>Entry(j),BorderThickness=new Thickness(0),Background=B("Paper"),
                ItemContainerStyle=(Style)Resources["Entry"],ItemsSource=jobs.ToArray(),HorizontalContentAlignment=HorizontalAlignment.Stretch};
            ScrollViewer.SetHorizontalScrollBarVisibility(list,ScrollBarVisibility.Disabled);
            ScrollViewer.SetVerticalScrollBarVisibility(list,ScrollBarVisibility.Auto);
            ScrollViewer.SetCanContentScroll(list,true);
            VirtualizingPanel.SetIsVirtualizing(list,true);
            VirtualizingPanel.SetVirtualizationMode(list,VirtualizationMode.Recycling);
            VirtualizingPanel.SetScrollUnit(list,ScrollUnit.Pixel);
            list.PreviewKeyDown+=(_,e)=>{if(e.Key==Key.Delete&&list.SelectedItem is Job j){Remove(j);e.Handled=true;}};
            var count=current.FileCount.ToString("N0");
            string label=pack?"共 "+count+" 个文件":"已选 "+count+" / "+current.Package.Files.ToString("N0")+" 个原文件";
            var total=T(Format.Size(current.Bytes),13,"Sub");total.ToolTip=Format.Bytes(current.Bytes);
            var foot=Col(Line(),Space(Pair(T(label,13,"Sub"),total),24,14,24,16));
            if(!pack&&!current.Ready)foot.Children.Add(Space(T("请核对原文件的数量和总大小。",13,"Error"),24,0,16,14));
            return Dock(header,list,foot);
        }
    }
}
