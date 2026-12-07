using System;
sealed class BindingTests {
    static void Check(bool ok,string name){if(!ok)throw new Exception("FAIL: "+name);}
    static void Reject(string ini){
        try{SmartAlign.ConfigureKeys(ini,false);}
        catch(InvalidOperationException){return;}
        throw new Exception("FAIL: conflict not rejected");
    }
    static void Main(){
        string ini="[Input]\r\nMapping.LeftFlipper = Key;225\r\nMapping.VRCenter = Key;93 | SDLJoy_1;5\r\nMapping.VRControllerCalibration = OpenXR;12 | Key;98 | Key;100\r\n[Player]\r\nSound = 1\r\n";
        string a=SmartAlign.ConfigureKeys(ini,false);
        Check(a.Contains("Mapping.VRControllerCalibration = OpenXR;12 | Key;93 | Key;100"),"cabinet keypad 5");
        Check(a.Contains("Mapping.VRCenter = Key;98 | SDLJoy_1;5"),"headset keypad 0 and retained alternative");
        Check(a.Contains("Mapping.LeftFlipper = Key;225")&&a.Contains("Sound = 1"),"other settings retained");
        Check(SmartAlign.ConfigureKeys(a,false)==a,"idempotent");
        string b=SmartAlign.ConfigureKeys(a,true);
        Check(b.Contains("Mapping.VRControllerCalibration = OpenXR;12 | Key;98 | Key;100"),"cabinet keypad 0");
        Check(b.Contains("Mapping.VRCenter = Key;93 | SDLJoy_1;5"),"headset keypad 5");
        Check(SmartAlign.ConfigureKeys(b,false)==a,"switch back");
        string empty=SmartAlign.ConfigureKeys("[Input]\r\n",false);
        Check(empty.Contains("Mapping.VRCenter = Key;98"),"override implicit keypad 5 default");
        Reject("[Input]\nMapping.Start = Key;93\n");
        Reject("[Input]\nMapping.Start = Key;98 & Key;225\n");
        Reject("[Input]\nMapping.VRCenter = OpenXR;12\n");
        Reject("[Input]\nMapping.VRControllerCalibration = Key;93 & Key;225\n");
        Console.WriteLine("PASS: Pinscape key defaults, swap, idempotency, retained mappings and conflicts");
    }
}
