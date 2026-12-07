using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Globalization;
using System.Diagnostics;
using System.Drawing;
using System.Windows.Forms;

sealed class SmartAlign : Form {
    static readonly CultureInfo Inv=CultureInfo.InvariantCulture;
    static readonly Encoding Bytes=Encoding.GetEncoding(28591);
    static readonly string Home=AppDomain.CurrentDomain.BaseDirectory;
    readonly TextBox exe=new TextBox(), ini=new TextBox();
    readonly NumericUpDown[] values=new NumericUpDown[7];
    readonly ComboBox alignmentKey=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList};
    readonly CheckBox automatic=new CheckBox{Text="Align automatically at table launch",AutoSize=true};
    readonly Label status=new Label{AutoSize=false,Height=56,Width=650};
    string Target { get { return Path.Combine(Path.GetDirectoryName(exe.Text),"plugins","SmartAlign"); } }
    static string DefaultIni { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),@"VPinballX\10.8\VPinballX.ini"); } }
    [STAThread] static void Main(){
        Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);Application.Run(new SmartAlign());
    }
    SmartAlign(){
        Text="VPX SmartAlign - dock setup";ClientSize=new Size(680,575);
        FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=false;StartPosition=FormStartPosition.CenterScreen;
        AddPath("VPX BGFX executable",exe,12,"VPX BGFX|VPinballX_BGFX64.exe",true);
        AddPath("VPX settings INI",ini,69,"VPX settings|*.ini",false);ini.Text=DefaultIni;
        var hint=new Label{Left=14,Top=125,Width=650,Height=42,Text="Measure from the midpoint of the two tracked grip origins to the physical lockbar center. All distances are cm. Yaw rotates the left-to-right dock baseline toward the lockbar's left-to-right axis."};Controls.Add(hint);
        string[] names={"Physical lockbar width","Lockbar center right (+right)","Lockbar center forward (+away)","Lockbar center up (+up)","Dock-to-lockbar yaw (degrees)","Horizontal grip separation","Right grip height minus left"};
        decimal[] min={25,-300,-300,-200,-180,4,-100},max={150,300,300,200,180,150,100},initial={65,-20,-90,0,0,15,0};
        for(int i=0;i<7;i++){
            int y=170+i*32;Controls.Add(new Label{Left=14,Top=y+4,Width=390,Text=names[i]});
            values[i]=new NumericUpDown{Left=410,Top=y,Width=130,DecimalPlaces=1,Minimum=min[i],Maximum=max[i],Value=initial[i],Increment=.5m};
            Controls.Add(values[i]);
        }
        Controls.Add(new Label{Left=14,Top=400,Width=390,Text="Cabinet alignment key (Pinscape keyboard)"});
        alignmentKey.SetBounds(410,396,250,28);
        alignmentKey.Items.AddRange(new object[]{"Numpad 5 (headset: Numpad 0)","Numpad 0 (headset: Numpad 5)"});
        alignmentKey.SelectedIndex=0;Controls.Add(alignmentKey);
        automatic.Left=14;automatic.Top=435;Controls.Add(automatic);
        var save=new Button{Left=14,Top=465,Width=160,Height=32,Text="Install / save"};
        var disable=new Button{Left=185,Top=465,Width=160,Height=32,Text="Disable plugin"};
        var log=new Button{Left=356,Top=465,Width=140,Height=32,Text="View log"};
        Controls.AddRange(new Control[]{save,disable,log});status.Left=14;status.Top=505;Controls.Add(status);
        status.Text="Example measurements only. Select your VPX executable and enter your actual dock dimensions.";
        save.Click+=(s,e)=>Run(()=>Install(true));disable.Click+=(s,e)=>Run(()=>Install(false));
        log.Click+=(s,e)=>Run(()=>{var f=Path.Combine(Target,"settings","alignment.log");if(!File.Exists(f))throw new Exception("No alignment log yet.");Process.Start("notepad.exe","\""+f+"\"");});
    }
    void AddPath(string title,TextBox box,int y,string filter,bool load){
        Controls.Add(new Label{Left=14,Top=y,Width=650,Text=title});box.SetBounds(14,y+20,540,23);Controls.Add(box);
        var pick=new Button{Left=562,Top=y+18,Width=100,Height=27,Text="Browse..."};
        Controls.Add(pick);pick.Click+=(s,e)=>Run(()=>{using(var d=new OpenFileDialog{Filter=filter,CheckFileExists=true}){if(File.Exists(box.Text))d.FileName=box.Text;if(d.ShowDialog(this)==DialogResult.OK){box.Text=d.FileName;if(load)LoadProfile();else LoadKeys();}}});
    }
    void Run(Action action){try{action();}catch(Exception e){MessageBox.Show(this,e.Message,Text,MessageBoxButtons.OK,MessageBoxIcon.Warning);}}
    void LoadKeys(){
        if(!File.Exists(ini.Text))return;
        string t=Bytes.GetString(File.ReadAllBytes(ini.Text));
        string binding=Read(t,"Input","Mapping.VRControllerCalibration");
        alignmentKey.SelectedIndex=binding.Split('|').Any(x=>x.Trim()=="Key;98") && !binding.Split('|').Any(x=>x.Trim()=="Key;93")?1:0;
    }
    void LoadProfile(){
        LoadKeys();
        string f=Path.Combine(Target,"settings","cabinet.txt");
        if(!File.Exists(f)){status.Text="New cabinet: enter measurements before installing. Auto-align defaults off.";automatic.Checked=false;return;}
        var p=File.ReadAllText(f).Split((char[])null,StringSplitOptions.RemoveEmptyEntries);
        if(p.Length!=8)throw new Exception("Invalid saved profile.");
        for(int i=0;i<7;i++){decimal n=decimal.Parse(p[i],Inv)*(i==4?1:100);values[i].Value=n;}
        automatic.Checked=p[7]=="1";status.Text="Saved cabinet profile loaded.";
    }
    static string Read(string text,string section,string key){
        bool inside=false;
        foreach(string raw in text.Split('\n')){
            string line=raw.Trim();if(line.StartsWith("["))inside=line.Equals("["+section+"]",StringComparison.OrdinalIgnoreCase);
            int eq=line.IndexOf('=');if(inside&&eq>=0&&line.Substring(0,eq).Trim().Equals(key,StringComparison.OrdinalIgnoreCase))return line.Substring(eq+1).Trim();
        }
        return "";
    }
    static string Put(string text,string section,string key,string value){
        var lines=Regex.Split(text.TrimEnd(),"\r?\n").ToList();
        int at=lines.FindIndex(l=>l.Trim().Equals("["+section+"]",StringComparison.OrdinalIgnoreCase));
        if(at<0){lines.Add("["+section+"]");at=lines.Count-1;}
        int end=at+1;
        while(end<lines.Count&&!lines[end].TrimStart().StartsWith("[")){
            if(Regex.IsMatch(lines[end],@"^\s*"+Regex.Escape(key)+@"\s*=",RegexOptions.IgnoreCase))lines.RemoveAt(end);else end++;
        }
        lines.Insert(end,key+" = "+value);return String.Join("\r\n",lines)+"\r\n";
    }
    // SDL scancodes, not Windows virtual-key codes. Key;93 = KP_5, Key;98 = KP_0.
    // Preserve other alternative bindings; refuse chords/other actions that use these keys.
    internal static string ConfigureKeys(string text,bool useNumpadZero){
        const string controller="Mapping.VRControllerCalibration", headset="Mapping.VRCenter";
        const string reserved=@"(?:Key;(?:93|98)|OpenXR;12)(?!\d)";
        string cabinet=useNumpadZero?"Key;98":"Key;93", fallback=useNumpadZero?"Key;93":"Key;98";
        bool inside=false;
        foreach(string raw in text.Split('\n')){
            string line=raw.Trim();
            if(line.StartsWith("["))inside=line.Equals("[Input]",StringComparison.OrdinalIgnoreCase);
            if(!inside)continue;
            int eq=line.IndexOf('=');
            if(eq<0)continue;
            string name=line.Substring(0,eq).Trim();
            if(!name.StartsWith("Mapping.",StringComparison.OrdinalIgnoreCase))continue;
            bool isController=name.Equals(controller,StringComparison.OrdinalIgnoreCase);
            bool isHeadset=name.Equals(headset,StringComparison.OrdinalIgnoreCase);
            foreach(string part in line.Substring(eq+1).Split('|')){
                string term=part.Trim();
                if(!Regex.IsMatch(term,reserved,RegexOptions.IgnoreCase))continue;
                if((isController||isHeadset) && (term=="Key;93"||term=="Key;98"))continue;
                if(isController && term=="OpenXR;12")continue;
                throw new InvalidOperationException("Alignment key conflict in "+name+": "+term+". Free that binding in VPX first.");
            }
        }
        Func<string,string[]> other=key=>Read(text,"Input",key).Split('|').Select(x=>x.Trim())
            .Where(x=>x.Length>0 && x!="Key;93" && x!="Key;98" && x!="OpenXR;12").ToArray();
        string c=String.Join(" | ",new[]{"OpenXR;12",cabinet}.Concat(other(controller)).Distinct());
        string h=String.Join(" | ",new[]{fallback}.Concat(other(headset)).Distinct());
        return Put(Put(text,"Input",controller,c),"Input",headset,h);
    }
    static void Atomic(string file,string text,Encoding enc){
        string temp=file+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{File.WriteAllText(temp,text,enc);if(File.Exists(file))File.Replace(temp,file,null);else File.Move(temp,file);}
        finally{if(File.Exists(temp))File.Delete(temp);}
    }
    void Install(bool on){
        if(Process.GetProcesses().Any(p=>p.ProcessName.StartsWith("VPinballX",StringComparison.OrdinalIgnoreCase)))throw new Exception("Close VPX before changing settings.");
        if(!File.Exists(exe.Text)||!Path.GetFileName(exe.Text).Equals("VPinballX_BGFX64.exe",StringComparison.OrdinalIgnoreCase))throw new Exception("Select your VPinballX_BGFX64.exe.");
        if(!File.Exists(ini.Text))throw new Exception("Select your existing VPX settings INI.");
        string target=Target,settings=Path.Combine(target,"settings");
        string bom=Bytes.GetString(Encoding.UTF8.GetPreamble());
        // Read bytes without losing a BOM or non-ASCII settings.
        string old=Bytes.GetString(File.ReadAllBytes(ini.Text));
        bool marked=old.StartsWith(bom,StringComparison.Ordinal);
        string next=marked?old.Substring(bom.Length):old;
        if(old.StartsWith("\u00ff\u00fe",StringComparison.Ordinal)||old.StartsWith("\u00fe\u00ff",StringComparison.Ordinal))throw new Exception("UTF-16 INI is not supported in this preview.");
        if(on){
            if(Read(next,"Plugin.DockAlign","Enable")=="1")throw new Exception("Disable Ghostie's DockAlign in VPX before enabling SmartAlign.");
            next=ConfigureKeys(next,alignmentKey.SelectedIndex==1);
            next=Put(next,"PlayerVR","ControllerLockbarScale","1");
            next=Put(next,"PlayerVR","ControllerCabYOffset","0");
            next=Put(next,"Player","LockbarWidth",values[0].Value.ToString(Inv));
            if(MessageBox.Show(this,"Confirm the measurements are for your actual controller grip origins, not the sample defaults. SmartAlign will set the selected Numpad 5/0 pair for cabinet and headset alignment, reserve left-stick click for alignment, and set the global VR scale/offset settings.","Install SmartAlign",MessageBoxButtons.OKCancel,MessageBoxIcon.Question)!=DialogResult.OK)return;
            foreach(string file in new[]{@"plugin\plugin.cfg",@"plugin\SmartAlignPlugin.dll",@"layer\SmartAlign.json",@"layer\SmartAlign.dll"})
                if(!File.Exists(Path.Combine(Home,file)))throw new Exception("Missing package file: "+file);
            Directory.CreateDirectory(settings);Directory.CreateDirectory(Path.Combine(target,"layer"));
            File.Copy(Path.Combine(Home,@"plugin\plugin.cfg"),Path.Combine(target,"plugin.cfg"),true);
            File.Copy(Path.Combine(Home,@"plugin\SmartAlignPlugin.dll"),Path.Combine(target,"SmartAlignPlugin.dll"),true);
            File.Copy(Path.Combine(Home,@"layer\SmartAlign.json"),Path.Combine(target,@"layer\SmartAlign.json"),true);
            File.Copy(Path.Combine(Home,@"layer\SmartAlign.dll"),Path.Combine(target,@"layer\SmartAlign.dll"),true);
            string profile=String.Join(" ",values.Select((v,i)=>(v.Value/(i==4?1:100)).ToString(Inv)))+" "+(automatic.Checked?"1":"0")+"\n";
            Atomic(Path.Combine(settings,"cabinet.txt"),profile,new UTF8Encoding(false));
        }
        next=Put(next,"Plugin.SmartAlign","Enable",on?"1":"0");if(marked)next=bom+next;
        if(Bytes.GetString(File.ReadAllBytes(ini.Text))!=old)throw new Exception("VPX settings changed while installing. Close VPX and retry.");
        string backup=ini.Text+".smartalign-"+DateTime.Now.ToString("yyyyMMdd-HHmmss-fffffff",Inv)+".bak";
        File.Copy(ini.Text,backup);Atomic(ini.Text,next,Bytes);
        status.Text=(on?"Installed. Launch a VR table with controllers docked.":"Disabled. VR settings retained; restore the original backup if needed.")+"\nINI backup: "+backup;
    }
}
