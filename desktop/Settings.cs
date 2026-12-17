using System;
using System.Windows;
using System.Windows.Controls;

namespace Studio {
    internal partial class Shell {
        Border Field(UIElement value){
            var field=Box(value,"Paper",0,6);field.Height=38;field.BorderBrush=B("Edge");field.BorderThickness=new Thickness(1);
            return field;
        }
        UIElement OutputName(){
            bool pack=current.Pack;
            var editor=new TextBox{FontSize=13,Text=current.Name,IsReadOnly=current.Empty,MaxLength=pack?250:255,
                VerticalAlignment=VerticalAlignment.Center,Padding=new Thickness(0)};
            Label(editor,current.Title);
            var hint=Brief(current.Empty?"自动命名":current.DefaultName,13,"Quiet");hint.IsHitTestVisible=false;
            var box=new Grid();
            box.Children.Add(hint);box.Children.Add(editor);
            var suffix=Space(T(".shit",13,"Sub",true),8,0,0);
            var field=Field(Space(pack?(FrameworkElement)Pair(box,suffix):box,12,0,12));
            void Refresh(){
                hint.Visibility=string.IsNullOrEmpty(editor.Text)?Visibility.Visible:Visibility.Collapsed;
                var value=editor.Text;
                if(pack&&value.Length>5&&value.EndsWith(".shit",StringComparison.OrdinalIgnoreCase)){
                    value=value.Substring(0,value.Length-5);
                    suffix.Visibility=Visibility.Collapsed;
                }else suffix.Visibility=Visibility.Visible;
                if(!current.Empty)current.CustomName=value;
            }
            editor.TextChanged+=(_,__)=>Refresh();
            hint.Visibility=string.IsNullOrEmpty(editor.Text)?Visibility.Visible:Visibility.Collapsed;
            editor.GotKeyboardFocus+=(_,__)=>{field.BorderBrush=B("FocusColor");editor.SelectAll();};
            editor.LostKeyboardFocus+=(_,__)=>field.BorderBrush=B("Edge");
            if(current.Empty){
                editor.Focusable=false;editor.IsHitTestVisible=false;
                field.ToolTip="添加文件后可自定义名称。";
            }
            return field;
        }
        UIElement Location(){
            var choose=ButtonOf("选择保存位置","",ChooseFolder,"",38,11);
            choose.HorizontalContentAlignment=HorizontalAlignment.Stretch;
            var value=Brief(Format.Compact(current.Folder)??current.Fallback,13);
            value.ToolTip=current.Folder??current.Fallback;
            var icon=Art.Icon("dir",17,B("Sub"));icon.HorizontalAlignment=HorizontalAlignment.Left;
            var line=Pair(Space(value,25,0,8),T("…",16,"Sub",true));
            line.Children.Add(icon);choose.Content=line;
            choose.ToolTip=(current.Folder??current.Fallback)+"   Ctrl + S";
            if(current.Directory==null)return choose;
            var clear=IconBtn("恢复默认位置","retry",()=>{current.Directory=null;Render();});
            return Pair(choose,Space(clear,4));
        }

        UIElement Conflict(){
            var panel=new Grid();
            for(int i=0;i<2;++i){
                bool skip=i==1,selected=skip==current.Skip;
                var choice=ButtonOf(skip?"停止并提示":"自动重命名","",()=>{current.Skip=skip;Render();},"plain",31,5);
                choice.Foreground=B(selected?"Ink":"Sub");
                choice.FontWeight=selected?FontWeights.SemiBold:FontWeights.Normal;
                if(selected){choice.Background=B("Paper");choice.BorderBrush=B("Edge");}
                panel.ColumnDefinitions.Add(new ColumnDefinition());
                Grid.SetColumn(choice,i);panel.Children.Add(choice);
            }
            return Box(panel,"Disabled",3,7);
        }
        FrameworkElement Afterward(){
            var button=ButtonOf("完成后打开文件夹","",()=>{current.Reveal=!current.Reveal;Render();},"plain",31,0);
            var check=Box(current.Reveal?Art.Icon("tick",13,B("Paper")):null,current.Reveal?"Ink":"Paper",0,4);
            check.Width=check.Height=16;check.BorderBrush=B(current.Reveal?"Ink":"Edge");check.BorderThickness=new Thickness(1);
            button.Content=Row(check,Space(T("完成后打开文件夹",13),9));
            button.HorizontalAlignment=HorizontalAlignment.Left;
            Label(button,current.Reveal?"完成后打开文件夹，已选":"完成后打开文件夹，未选");
            return button;
        }
        UIElement SettingsView(){
            var name=T(current.Title,13,"Sub");
            var place=T("保存位置",13,"Sub");
            var conflict=T("遇到同名项目",13,"Sub");
            var open=Afterward();
            var fields=Col(T("输出设置",16,"Ink",true),name,OutputName(),place,Location(),conflict,Conflict(),open);
            string reminder=current.Pack?"请保留全部原件，解压时需要。":
                current.Grouped?"文件名和目录结构沿用原件。":"解压需要对应的原文件。";
            var note=Row(Art.Icon("info",15,B("Sub")),Space(T(reminder,13,"Sub"),7));
            primary=ButtonOf("开始"+current.Action,"",()=>_=Execute(),"accent",43,12);
            primary.FontSize=15;primary.ToolTip="Ctrl + Enter";
            primary.IsEnabled=current.Ready;
            if(!primary.IsEnabled){primary.Tag="idle";primary.Background=B("Disabled");primary.Foreground=B("Sub");}
            var amount=current.Pack?"1 KB":current.Package==null?"—":Format.Size(current.Package.Bytes);
            var size=T(amount,14,"Ink",true);
            if(current.Pack||current.Package!=null)size.ToolTip=Format.Bytes(current.Pack?1024:current.Package.Bytes);
            var estimate=Pair(T(current.Pack?"压缩包总大小":"解压后大小",13,"Sub"),size);
            var lower=Col(Line(),Space(estimate,0,14),Space(note,0,9,0,16),primary);
            var scroller=new ScrollViewer{Content=fields,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,
                HorizontalScrollBarVisibility=ScrollBarVisibility.Disabled,Focusable=false};
            void Adjust(double height){
                bool small=height<345;
                Space(name,0,small?12:23,0,small?6:8);
                Space(place,0,small?11:17,0,small?6:8);
                Space(conflict,0,small?11:17,0,small?6:8);
                Space(open,0,small?6:11);
            }
            Adjust(Height-233);
            scroller.SizeChanged+=(_,e)=>Adjust(e.NewSize.Height);
            return Space(Dock(null,scroller,lower),23,25,23,24);
        }
    }
}
