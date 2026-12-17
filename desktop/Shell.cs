using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Shell;

[assembly:AssemblyTitle("SHIT")]
[assembly:AssemblyCompany("赤石科技")]
[assembly:AssemblyVersion("1.0.0.0")]
[assembly:AssemblyFileVersion("1.0.0.0")]
[assembly:AssemblyInformationalVersion("1.0")]
[assembly:AssemblyProduct("SHIT")]
[assembly:AssemblyDescription("SHIT · 赤石压缩")]
namespace Studio {
    internal partial class Shell:Window {
        internal readonly Batch compress=new Batch(true), extract=new Batch(false);
        internal Batch current;
        internal bool night;
        internal bool Busy=>cts!=null||loading!=null;
        CancellationTokenSource loading;
        CancellationTokenSource cts;
        bool closeWhenIdle;
        string warning;
        readonly Dictionary<string,Brush> colors=new Dictionary<string,Brush>();
        Grid root;
        Border chrome;
        Border surface;
        Button primary;
        Border settings;
        TextBlock message;
        static readonly string themeFile=System.IO.Path.Combine(Environment.GetFolderPath(
            Environment.SpecialFolder.LocalApplicationData),"SHIT Studio","dark");

        [STAThread] public static void Main(string[] args) {
            var app=new Application();
            try{
                var w=new Shell(File.Exists(themeFile));
                if(args.Length>0) w.Loaded+=async(_,__)=>{
                    if(args.Length==1&&IsArchive(args[0]))w.Switch(false);
                    await w.AddFiles(args.Select(System.IO.Path.GetFullPath).ToArray());
                };
                app.Run(w);
            }catch(Exception e){ MessageBox.Show(e.Message,"SHIT",MessageBoxButton.OK,MessageBoxImage.Error); }
        }
        public Shell(bool dark=false){
            night=dark;current=compress;
            Title="SHIT · 赤石压缩";
            MinWidth=766;MinHeight=526;
            Width=Math.Min(926,SystemParameters.WorkArea.Width);
            Height=Math.Min(596,SystemParameters.WorkArea.Height);
            WindowStartupLocation=WindowStartupLocation.CenterScreen;
            FontFamily=new FontFamily("Segoe UI, Microsoft YaHei UI");
            FontSize=14; UseLayoutRounding=true;
            TextOptions.SetTextFormattingMode(this,TextFormattingMode.Display);
            using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("Styles.xaml"))
                Resources=(ResourceDictionary)XamlReader.Load(stream);
            WindowChrome.SetWindowChrome(this,new WindowChrome{
                CaptionHeight=53,ResizeBorderThickness=new Thickness(6),
                GlassFrameThickness=new Thickness(0),CornerRadius=new CornerRadius(7),UseAeroCaptionButtons=false});
            StateChanged+=(_,__)=>{FramePadding();CaptionButtons();};
            PreviewKeyDown+=KeyboardCommand;
            Closing+=(_,e)=>{
                if(Busy){e.Cancel=true;closeWhenIdle=true;Stop();}
            };
            AllowDrop=true;
            DragOver+=(_,e)=>{
                e.Effects=!Busy && e.Data.GetDataPresent(DataFormats.FileDrop)?DragDropEffects.Copy:DragDropEffects.None;
                e.Handled=true;
            };
            Drop+=async(_,e)=>{
                if(Busy || e.Handled)return;
                e.Handled=true;
                if(e.Data.GetData(DataFormats.FileDrop) is string[] paths){
                    if(current.Pack&&(current.Empty||current.Completed)&&paths.Length==1&&IsArchive(paths[0]))Switch(false);
                    await AddFiles(paths);
                }
            };
            Render();
        }
        void Palette(){
            void Set(string key,string light,string dark){Resources[key]=colors[key]=Art.Ink(night?dark:light);}
            Set("Paper","#FFFFFF","#1B1C1E");Set("Panel","#F7F7F8","#232427");
            Set("Ink","#1C1D21","#F3F3F5");Set("Sub","#61646B","#B4B6BD");
            Set("Quiet","#70737B","#A0A3AB");Set("Line","#E6E6E8","#343538");
            Set("Edge","#DADADD","#434449");Set("Tint","#0D13141B","#12FFFFFF");
            Set("Accent","#FF792E","#FF8B42");Set("ActionText","#20150C","#21150C");
            Set("FocusColor","#D85D13","#FF9D59");Set("Green","#14744B","#60D59B");
            Set("Error","#B02A27","#FFA29D");Set("Warning","#FFF2EA","#3F2D24");
            Set("Disabled","#E8E8EB","#35363A");Set("Track","#E9E9EB","#38393E");
            Foreground=B("Ink");Background=B("Paper");
        }
        Brush B(string key)=>colors[key];
        public static T Space<T>(T e,double l=0,double top=0,double r=0,double b=0) where T:FrameworkElement {
            e.Margin=new Thickness(l,top,r,b);return e;
        }
        static void Label(DependencyObject obj,string name)=>AutomationProperties.SetName(obj,name);
        static StackPanel Col(params UIElement[] items){
            var p=new StackPanel();
            foreach(var item in items)if(item!=null)p.Children.Add(item);
            return p;
        }
        static StackPanel Row(params UIElement[] items){
            var p=Col(items);p.Orientation=Orientation.Horizontal;p.VerticalAlignment=VerticalAlignment.Center;return p;
        }
        static Grid Pair(UIElement stretch,UIElement right){
            var grid=new Grid();grid.ColumnDefinitions.Add(new ColumnDefinition());
            grid.ColumnDefinitions.Add(new ColumnDefinition{Width=GridLength.Auto});
            grid.Children.Add(stretch);Grid.SetColumn(right,1);grid.Children.Add(right);return grid;
        }
        static DockPanel Dock(UIElement top,UIElement fill,UIElement bottom=null) {
            var p=new DockPanel();
            if(top!=null){DockPanel.SetDock(top,System.Windows.Controls.Dock.Top);p.Children.Add(top);}
            if(bottom!=null){DockPanel.SetDock(bottom,System.Windows.Controls.Dock.Bottom);p.Children.Add(bottom);}
            p.Children.Add(fill);
            return p;
        }
        static FrameworkElement Center(FrameworkElement e){
            e.HorizontalAlignment=HorizontalAlignment.Center;e.VerticalAlignment=VerticalAlignment.Center;return e;
        }
        TextBlock T(string text,double size=14,string key="Ink",bool strong=false) {
            return new TextBlock{Text=text,FontSize=size,Foreground=B(key),FontWeight=strong?FontWeights.SemiBold:FontWeights.Normal,
                TextWrapping=TextWrapping.Wrap,VerticalAlignment=VerticalAlignment.Center};
        }
        TextBlock Brief(string text,double size=14,string key="Ink",bool strong=false) {
            var t=T(text,size,key,strong);t.TextWrapping=TextWrapping.NoWrap;
            t.TextTrimming=TextTrimming.CharacterEllipsis;t.ToolTip=text;return t;
        }
        Border Line()=>new Border{Background=B("Line"),Height=1};
        Border Box(UIElement inside,string fill,double pad=0,double round=0){
            return new Border{Child=inside,Padding=new Thickness(pad),Background=B(fill),CornerRadius=new CornerRadius(round)};
        }
        Button ButtonOf(string label,string icon,Action action,string kind="",double height=36,double pad=14){
            var btn=new Button{Tag=kind,Height=height,Padding=new Thickness(pad,0,pad,0)};
            var text=new TextBlock{Text=label,VerticalAlignment=VerticalAlignment.Center};
            if(icon=="")btn.Content=text;
            else if(label=="")btn.Content=Art.Icon(icon,17);
            else btn.Content=Row(Space(Art.Icon(icon,17),0,0,7),text);
            Label(btn,label);
            btn.Click+=(_,__)=>{try{action();}catch(Exception ex){Alert(ex.Message);}};
            return btn;
        }
        Button IconBtn(string text,string icon,Action action,double width=32,double height=32){
            var b=ButtonOf("",icon,action,"plain",height,0);b.Width=width;b.ToolTip=text;
            Label(b,text);b.Foreground=B("Sub");return b;
        }
        void Toggle(){
            if(Busy)return;
            night=!night;
            try {
                if(night){
                    Directory.CreateDirectory(System.IO.Path.GetDirectoryName(themeFile));File.WriteAllText(themeFile,"1");
                }else if(File.Exists(themeFile))File.Delete(themeFile);
            }catch(Exception ex) when(ex is IOException||ex is UnauthorizedAccessException){
                warning="主题偏好暂时无法保存。";
            }
            Render();
        }
        internal void Switch(bool pack){
            if(Busy)return;
            current=pack?compress:extract;warning=null;Render();
        }
        void FramePadding(){
            var p=SystemParameters.WindowResizeBorderThickness.Left+SystemParameters.WindowNonClientFrameThickness.Left;
            root.Margin=WindowState==WindowState.Maximized?new Thickness(p):new Thickness(0);
        }
        void CaptionButtons(){
            bool big=WindowState==WindowState.Maximized;
            var theme=IconBtn(night?"切换为浅色":"切换为深色",night?"sun":"moon",Toggle);
            theme.IsEnabled=!Busy;
            var min=IconBtn("最小化","min",()=>WindowState=WindowState.Minimized,41,34);
            var max=IconBtn(big?"还原":"最大化",big?"restore":"max",
                ()=>WindowState=big?WindowState.Normal:WindowState.Maximized,41,34);
            var close=ButtonOf("","close",Close,"close",34,0);Label(close,"关闭");close.Width=41;
            var divider=new Border{Width=1,Height=16,Background=B("Edge")};
            chrome.Child=Row(theme,Space(divider,10,0,8),min,max,close);
            WindowChrome.SetIsHitTestVisibleInChrome(chrome,true);
        }
        UIElement Titlebar(){
            var brand=T("SHIT",20,"Ink",true);brand.FontFamily=new FontFamily("Segoe UI");brand.FontWeight=FontWeights.Black;
            var left=Space(Row(Art.Mark(37),Space(brand,8)),18);left.HorizontalAlignment=HorizontalAlignment.Left;
            var top=new Grid{Height=62,Background=B("Paper")};top.Children.Add(left);
            var tabs=Row();
            foreach(var pack in new[]{true,false}){
                bool active=current.Pack==pack;
                var b=ButtonOf(pack?"压缩":"解压",pack?"compress":"extract",()=>Switch(pack),"plain",37,18);
                b.FontSize=15;b.Foreground=B(active?"Ink":"Sub");b.IsEnabled=!Busy;
                if(active)b.FontWeight=FontWeights.SemiBold;
                var holder=new Grid{Width=104,Height=62};
                holder.Children.Add(b);
                if(active)holder.Children.Add(new Border{Background=B("Accent"),Height=3,Width=65,
                    CornerRadius=new CornerRadius(1.5),VerticalAlignment=VerticalAlignment.Bottom});
                tabs.Children.Add(holder);
            }
            WindowChrome.SetIsHitTestVisibleInChrome(tabs,true);top.Children.Add(Center(tabs));
            chrome=Space(new Border{HorizontalAlignment=HorizontalAlignment.Right,VerticalAlignment=VerticalAlignment.Center},0,0,7);
            CaptionButtons();top.Children.Add(chrome);
            return Col(top,Line());
        }
        void Alert(string value){
            warning=value;
            if(message!=null){message.Text=value??"";message.ToolTip=value;messageBox.Visibility=string.IsNullOrEmpty(value)?Visibility.Collapsed:Visibility.Visible;}
        }
        Border messageBox;
        void Render(){
            if(closeWhenIdle&&!Busy){Close();return;}
            Palette();
            primary=null;
            root=new Grid{Background=B("Paper")};FramePadding();
            var layout=new Grid();
            layout.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(1,GridUnitType.Star)});
            layout.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(310)});
            surface=Box(null,"Paper");
            settings=Box(null,"Panel");settings.BorderBrush=B("Line");settings.BorderThickness=new Thickness(1,0,0,0);
            Grid.SetColumn(settings,1);layout.Children.Add(surface);layout.Children.Add(settings);
            message=T(warning,13,"Error");message.MaxHeight=62;message.ToolTip=warning;
            messageBox=Box(Pair(Space(message,15,6),Space(IconBtn("关闭提示","close",()=>Alert(null),28,28),6,5,7,5)),"Warning",0,6);
            Space(messageBox,22,4,22,17);Alert(warning);
            if(current.Completed)CompletedView();
            else if(cts!=null)ProgressView();
            else{
                surface.Child=Dock(null,current.Empty?EmptyView():QueueView(),messageBox);
                settings.Child=SettingsView();
            }
            root.Children.Add(Dock(Titlebar(),layout));
            Content=root;
        }
        void KeyboardCommand(object sender,KeyEventArgs e){
            if(Busy){
                if(e.Key==Key.Escape){Stop();e.Handled=true;}
                return;
            }
            if(e.Key==Key.Escape && warning!=null) Alert(null);
            else if(Keyboard.Modifiers==ModifierKeys.Control && e.Key==Key.D1) Switch(true);
            else if(Keyboard.Modifiers==ModifierKeys.Control && e.Key==Key.D2) Switch(false);
            else if(Keyboard.Modifiers==ModifierKeys.Control && e.Key==Key.O) Browse();
            else if(Keyboard.Modifiers==(ModifierKeys.Control|ModifierKeys.Shift) && e.Key==Key.O &&
                (current.Pack||current.Grouped&&!current.Completed)) BrowseFolder();
            else if(!current.Completed && Keyboard.Modifiers==ModifierKeys.Control && e.Key==Key.S) ChooseFolder();
            else if(!current.Completed && e.Key==Key.Enter && current.Ready && Keyboard.Modifiers==ModifierKeys.Control) _=Execute();
            else return;
            e.Handled=true;
        }
    }
}
