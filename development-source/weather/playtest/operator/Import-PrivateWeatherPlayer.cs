using System;
using System.IO;
using System.Diagnostics;
using System.Net;
using System.Net.Sockets;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Json;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Security.Principal;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

[DataContract]
sealed class PlayerInvitation {
    [DataMember(IsRequired=true)] public string format;
    [DataMember(IsRequired=true)] public string name;
    [DataMember(IsRequired=true)] public long expires;
    [DataMember(IsRequired=true)] public string token;
    [DataMember(IsRequired=true)] public string ca_pem;
    [DataMember(IsRequired=true)] public string ca_sha256;
    [DataMember] public string forward_host;
}

[DataContract]
sealed class SavedPlayer {
    [DataMember] public string token;
    [DataMember] public long expires;
    [DataMember] public bool logout = false;
}

static class ImportPrivateWeatherPlayer {
    static readonly UTF8Encoding Utf8 = new UTF8Encoding(false);
    static IPAddress PrivateHost(string value) {
        IPAddress address;
        if (String.IsNullOrEmpty(value) || !IPAddress.TryParse(value,out address) || value!=address.ToString()) return null;
        byte[] b = address.GetAddressBytes();
        if (b.Length==4 && (b[0]==10 || (b[0]==172 && b[1]>=16 && b[1]<=31) ||
            (b[0]==192 && b[1]==168) || (b[0]==100 && b[1]>=64 && b[1]<=127))) return address;
        if (b.Length==16 && (b[0]&0xfe)==0xfc) return address;
        return null;
    }
    static string Folder() {
        string local = Environment.GetEnvironmentVariable("LOCALAPPDATA");
        if (String.IsNullOrEmpty(local) || !Path.IsPathRooted(local)) throw new IOException("A Windows user profile is required.");
        return Path.Combine(local,"SaberTrialsPrivateWeatherAccounts");
    }

    static PlayerInvitation Read(string file, string expected) {
        PlayerInvitation packet;
        using (var input = File.OpenRead(file)) {
            if (input.Length > 16384) throw new InvalidDataException("The invitation is too large.");
            packet = (PlayerInvitation)new DataContractJsonSerializer(typeof(PlayerInvitation)).ReadObject(input);
        }
        long now = (long)(DateTime.UtcNow - new DateTime(1970,1,1)).TotalSeconds;
        if (packet.format != "sabertrials-weather-player-v1" || !Regex.IsMatch(packet.token ?? "", @"\A[A-Za-z0-9_-]{43}\z") ||
            String.IsNullOrWhiteSpace(packet.name) || packet.name.Length > 63 || Regex.IsMatch(packet.name, @"[\p{C}<>]") ||
            packet.expires <= now || packet.expires > now+8*3600+60)
            throw new InvalidDataException("The invitation is invalid or has expired.");
        var match = Regex.Match(packet.ca_pem ?? "",
            @"\A-----BEGIN CERTIFICATE-----\r?\n([A-Za-z0-9+/=\r\n]+)\r?\n-----END CERTIFICATE-----\s*\z");
        if (!match.Success) throw new InvalidDataException("The public CA is invalid.");
        byte[] der = Convert.FromBase64String(match.Groups[1].Value);
        string fingerprint;
        using (var hash = SHA256.Create())
            fingerprint = BitConverter.ToString(hash.ComputeHash(der)).Replace("-","").ToLowerInvariant();
        if (fingerprint != packet.ca_sha256 || (expected != null && !String.Equals(expected,fingerprint,StringComparison.OrdinalIgnoreCase)))
            throw new InvalidDataException("The public CA fingerprint does not match.");
        if (!String.IsNullOrEmpty(packet.forward_host) && PrivateHost(packet.forward_host)==null)
            throw new InvalidDataException("The operator address must belong to a private LAN or VPN.");
        using (var cert = new X509Certificate2(der)) {
            var ext = cert.Extensions["2.5.29.19"] as X509BasicConstraintsExtension;
            if (ext == null || !ext.CertificateAuthority || cert.NotAfter.ToUniversalTime() <= DateTime.UtcNow ||
                cert.NotBefore.ToUniversalTime() > DateTime.UtcNow)
                throw new InvalidDataException("The certificate issuer is invalid or has expired.");
        }
        return packet;
    }

    static void Install(PlayerInvitation packet, bool replace, bool interactive) {
        string folder = Folder();
        var info = new DirectoryInfo(folder);
        if (info.Exists && (info.Attributes & FileAttributes.ReparsePoint) != 0)
            throw new IOException("The private account directory must be an ordinary local folder.");
        var acl = new DirectorySecurity();
        var sid = WindowsIdentity.GetCurrent().User;
        acl.SetOwner(sid);
        acl.SetAccessRuleProtection(true,false);
        acl.AddAccessRule(new FileSystemAccessRule(sid,FileSystemRights.FullControl,
            InheritanceFlags.ContainerInherit | InheritanceFlags.ObjectInherit,PropagationFlags.None,AccessControlType.Allow));
        if (info.Exists) info.SetAccessControl(acl); else info.Create(acl);
        string session = Path.Combine(folder,"session.bin"), ca = Path.Combine(folder,"weather-ca.pem");
        if ((File.Exists(session) || File.Exists(ca)) && !replace) {
            if (!interactive || MessageBox.Show("Replace the current private weather test account with "+packet.name+"?",
                "Saber Trials private weather",MessageBoxButtons.YesNo) != DialogResult.Yes)
                throw new IOException("The private account already exists. Use --replace to replace that test account.");
        }
        byte[] plain;
        using (var stream = new MemoryStream()) {
            new DataContractJsonSerializer(typeof(SavedPlayer)).WriteObject(stream,new SavedPlayer {token=packet.token,expires=packet.expires});
            plain = stream.ToArray();
        }
        byte[] cipher;
        try { cipher = ProtectedData.Protect(plain,null,DataProtectionScope.CurrentUser); }
        finally { Array.Clear(plain,0,plain.Length); }
        string prefix = Path.Combine(folder,Guid.NewGuid().ToString("N"));
        string newCA = prefix+".pem", newSession = prefix+".bin", oldCA = prefix+".bak";
        string route = Path.Combine(folder,"weather-forward-host.txt"), newRoute=prefix+".txt", oldRoute=prefix+".old";
        bool hadCA = File.Exists(ca), installedCA = false, hadRoute=File.Exists(route), changedRoute=false;
        try {
            File.WriteAllText(newCA,packet.ca_pem,Utf8);
            if (!String.IsNullOrEmpty(packet.forward_host))
                File.WriteAllText(newRoute,packet.forward_host+"\n"+packet.expires.ToString(System.Globalization.CultureInfo.InvariantCulture),Utf8);
            using (var file = new FileStream(newSession,FileMode.CreateNew,FileAccess.Write,FileShare.None)) {
                byte[] marker = {83,84,65,67,1};
                file.Write(marker,0,marker.Length);
                file.Write(cipher,0,cipher.Length);
                file.Flush(true);
            }
            if (hadCA) File.Replace(newCA,ca,oldCA); else File.Move(newCA,ca);
            installedCA = true;
            if (File.Exists(newRoute)) {
                if (hadRoute) File.Replace(newRoute,route,oldRoute); else File.Move(newRoute,route);
                changedRoute=true;
            } else if (hadRoute) {
                File.Move(route,oldRoute);
                changedRoute=true;
            }
            if (File.Exists(session)) File.Replace(newSession,session,null); else File.Move(newSession,session);
        } catch {
            if (changedRoute) {
                if (hadRoute && File.Exists(route)) File.Replace(oldRoute,route,null);
                else if (hadRoute) File.Move(oldRoute,route);
                else File.Delete(route);
            }
            if (installedCA) {
                if (hadCA) File.Replace(oldCA,ca,null); else File.Delete(ca);
            }
            throw;
        } finally {
            foreach (string file in new[]{newCA,newSession,oldCA,newRoute,oldRoute}) if (File.Exists(file)) File.Delete(file);
        }
    }

    static async Task Relay(TcpClient caller,IPAddress address,SemaphoreSlim slots) {
        try {
            using (caller)
            using (var remote = new TcpClient(address.AddressFamily)) {
                var connection=remote.ConnectAsync(address,18444);
                if (await Task.WhenAny(connection,Task.Delay(3000))!=connection) return;
                await connection;
                using (var inbound=caller.GetStream())
                using (var outbound=remote.GetStream()) {
                    var send=inbound.CopyToAsync(outbound);
                    var receive=outbound.CopyToAsync(inbound);
                    // Each game HTTP request uses its own connection and a short timeout.
                    var first=await Task.WhenAny(send,receive,Task.Delay(12000));
                    if (first==send || first==receive) await first;
                }
            }
        } catch (IOException) {
        } catch (SocketException) {
        } catch (ObjectDisposedException) {
        } finally { slots.Release(); }
    }

    static string QuotedDirectory(string path) {
        int trailing=0;
        for (int k=path.Length-1;k>=0 && path[k]=='\\';k--) trailing++;
        return "\""+path+new string('\\',trailing)+"\"";
    }

    static int Pump(Process child,TcpListener listener,IPAddress address) {
        using (child) {
            var slots=new SemaphoreSlim(8);
            while (!child.WaitForExit(25)) {
                while (listener.Pending()) {
                    var local=listener.AcceptTcpClient();
                    if (slots.Wait(0)) {
                        var transfer=Relay(local,address,slots);
                        transfer.ContinueWith(t=>{var handled=t.Exception;},TaskContinuationOptions.OnlyOnFaulted);
                    } else local.Close();
                }
            }
            return child.ExitCode;
        }
    }

    static int PlayForwarded(string[] args) {
        if (args.Length!=3) throw new ArgumentException("Start the preview from its launcher.");
        string folder=Folder(), route=Path.Combine(folder,"weather-forward-host.txt");
        if (!File.Exists(route) || !File.Exists(Path.Combine(folder,"session.bin"))) throw new IOException("Import your operator's private invitation first.");
        string[] lines=File.ReadAllLines(route);
        IPAddress address=lines.Length==2?PrivateHost(lines[0]):null;
        long deadline;
        if (address==null || !Int64.TryParse(lines[1],out deadline) || deadline <= (DateTime.UtcNow-new DateTime(1970,1,1)).TotalSeconds)
            throw new IOException("The private invitation has expired or its operator address is invalid.");
        string data=Path.GetFullPath(args[1]),home=Path.GetFullPath(args[2]);
        string game=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"SaberTrials.x86_64.exe");
        if (!Directory.Exists(data) || !Directory.Exists(home) || !File.Exists(game))
            throw new IOException("The preview executable, GameData or the preview profile is missing.");
        var listener=new TcpListener(IPAddress.Loopback,18443);
        listener.ExclusiveAddressUse=true;
        try {
            try { listener.Start(8); } catch (SocketException) {
                throw new IOException("Local port 18443 is in use. Close the other private preview or SSH forward, then start this preview again.");
            }
            string pem=Environment.GetEnvironmentVariable("ST_PRIVATE_WEATHER_CA");
            if (String.IsNullOrEmpty(pem)) pem=Path.Combine(folder,"weather-ca.pem");
            if (!Path.IsPathRooted(pem) || !File.Exists(pem)) throw new IOException("Import this pair's public CA before starting.");
            var probe = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,"curl.exe")) {
                UseShellExecute=false,CreateNoWindow=true,
                Arguments="-q --silent --fail --noproxy * --no-location --max-redirs 0 --proto =https --tlsv1.2 " +
                    "--no-ca-native --ssl-revoke-best-effort --resolve localhost:18443:127.0.0.1 --connect-timeout 3 " +
                    "--max-time 6 --max-filesize 1024 --output NUL --cacert " + QuotedDirectory(pem) +
                    " https://localhost:18443/healthz"
            };
            if (Pump(Process.Start(probe),listener,address)!=0)
                throw new IOException("The private operator could not be verified. Check the current invitation, the private LAN or VPN connection, and the friend's address allowed by the operator.");
            var start=new ProcessStartInfo(game) {
                WorkingDirectory=data, UseShellExecute=false,
                Arguments="+set fs_basepath "+QuotedDirectory(data)+" +set fs_homepath "+QuotedDirectory(home)+
                    " +set fs_game SaberTrials +set com_unpackLibraries 0"
            };
            start.EnvironmentVariables["ST_PRIVATE_WEATHER_CA"]=pem;
            return Pump(Process.Start(start),listener,address);
        } finally { listener.Stop(); }
    }

    [STAThread]
    public static int Main(string[] args) {
        bool interactive = args.Length==0;
        bool forwarded=args.Length>0 && args[0]=="--play-forwarded";
        try {
            if (forwarded) return PlayForwarded(args);
            string file = null, fingerprint = null;
            bool replace = false;
            if (interactive) {
                using (var open = new OpenFileDialog()) {
                    open.Title = "Select your individual private weather invitation";
                    open.Filter = "Private weather invitations (*.json)|*.json";
                    if (open.ShowDialog()!=DialogResult.OK) return 0;
                    file = open.FileName;
                }
            } else {
                file = args[0];
                for (int i=1;i<args.Length;i++) {
                    if (args[i]=="--replace") replace = true;
                    else if (args[i]=="--fingerprint" && i+1<args.Length) fingerprint=args[++i];
                    else throw new ArgumentException("Use an invitation file, optional --fingerprint SHA256 and optional --replace.");
                }
            }
            PlayerInvitation packet = Read(file,fingerprint);
            if (interactive && MessageBox.Show("Import the private account "+packet.name+"?\n\nCompare this public CA fingerprint with your operator:\n"+
                packet.ca_sha256,"Saber Trials private weather",MessageBoxButtons.OKCancel)!=DialogResult.OK) return 0;
            Install(packet,replace,interactive);
            string message = "Imported private weather account "+packet.name+".";
            if (interactive) MessageBox.Show(message,"Saber Trials private weather"); else Console.WriteLine(message);
            return 0;
        } catch (Exception ex) {
            string message = ex.Message;
            if (interactive || (forwarded && !Console.IsErrorRedirected)) MessageBox.Show(message,"Saber Trials private weather");
            else Console.Error.WriteLine(message);
            return 1;
        }
    }
}
