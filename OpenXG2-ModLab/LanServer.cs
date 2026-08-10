using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Windows.Forms;

internal static class Wire
{
    internal const uint Magic = 0x3247584f;
    internal const ushort Version = 2;
    internal const int DiscoveryPort = 27888;
    internal const int StatePort = 27889;
    internal const int HeaderSize = 24;
    internal const int Discover = 1;
    internal const int Offer = 2;
    internal const int Hello = 3;
    internal const int Welcome = 4;
    internal const int Lobby = 5;
    internal const int Input = 6;
    internal const int Snapshot = 7;
    internal const int Ping = 8;
    internal const int Error = 9;
    internal const uint ModBuild = 0x20260809;
    internal const int LobbyHostScreenOffset = HeaderSize + 0;
    internal const int LobbyHostCursorOffset = HeaderSize + 4;
    internal const int LobbyHostEventOffset = HeaderSize + 8;
    internal const int LobbyHostEventSequenceOffset = HeaderSize + 12;
    internal const int LobbyGuestScreenOffset = HeaderSize + 16;
    internal const int LobbyGuestCursorOffset = HeaderSize + 20;
    internal const int LobbyGuestAckSequenceOffset = HeaderSize + 24;
    internal const int LobbySetupRevisionOffset = HeaderSize + 28;
    internal const int LobbyCommandFlagsOffset = HeaderSize + 32;
    internal const int LobbyRaceTypeOffset = HeaderSize + 36;
    internal const int LobbyBikeIdOffset = HeaderSize + 40;
    internal const int LobbyReadyOffset = HeaderSize + 44;
    internal const int LobbyTrackIdOffset = HeaderSize + 48;
    internal const int LobbyRouteIdOffset = HeaderSize + 52;
    internal const int LobbyLapsOffset = HeaderSize + 56;
    internal const int LobbyAiEnabledOffset = HeaderSize + 60;
    internal const int LobbyAiCountOffset = HeaderSize + 64;
    internal const int LobbyDifficultyOffset = HeaderSize + 68;
    internal const int LobbySize = HeaderSize + (18 * 4);
    internal const uint MenuRaceType = 2;
    internal const uint MenuWaiting = 1;
    internal const uint MenuEventRight = 2;
    internal const uint MenuLoading = 11;
    internal const uint MenuEventBack = 4;
    internal const uint MenuCommandResync = 1;
    internal const uint MenuCommandStart = 2;
    internal const uint MenuCommandKnownMask = MenuCommandResync | MenuCommandStart;
    internal const uint MaxCursor = 31;
    internal const uint MaxBikeId = 25;
    internal const uint MaxAiCount = 6;
    internal const uint MaxDifficulty = 15;
    internal const uint MaxRaceType = 15;
    internal const uint MaxTrackId = 63;
    internal const uint MaxRouteId = 15;
    internal const uint RoleHost = 1;
    internal const uint RoleGuest = 2;

    internal static uint ReadUInt32(byte[] data, int offset)
    {
        return BitConverter.ToUInt32(data, offset);
    }

    internal static ushort ReadUInt16(byte[] data, int offset)
    {
        return BitConverter.ToUInt16(data, offset);
    }

    internal static void WriteUInt32(byte[] data, int offset, uint value)
    {
        Buffer.BlockCopy(BitConverter.GetBytes(value), 0, data, offset, 4);
    }

    internal static void WriteUInt16(byte[] data, int offset, ushort value)
    {
        Buffer.BlockCopy(BitConverter.GetBytes(value), 0, data, offset, 2);
    }

    internal static void WriteHeader(
        byte[] data,
        ushort type,
        uint session,
        uint sequence,
        uint clientId)
    {
        WriteUInt32(data, 0, Magic);
        WriteUInt16(data, 4, Version);
        WriteUInt16(data, 6, type);
        WriteUInt32(data, 8, (uint)data.Length);
        WriteUInt32(data, 12, session);
        WriteUInt32(data, 16, sequence);
        WriteUInt32(data, 20, clientId);
    }

    internal static bool IsValid(byte[] data)
    {
        return data != null && data.Length >= HeaderSize &&
            ReadUInt32(data, 0) == Magic &&
            ReadUInt16(data, 4) == Version &&
            ReadUInt32(data, 8) == data.Length;
    }

    internal static byte[] WelcomePacket(
        uint session,
        uint clientId,
        uint role,
        uint players)
    {
        byte[] packet = new byte[32];
        WriteHeader(packet, Welcome, session, 0, clientId);
        WriteUInt32(packet, 24, role);
        WriteUInt32(packet, 28, players);
        return packet;
    }

    internal static byte[] ErrorPacket(uint session, uint code, string message)
    {
        byte[] packet = new byte[124];
        WriteHeader(packet, Error, session, 0, 0);
        WriteUInt32(packet, 24, code);
        byte[] text = Encoding.ASCII.GetBytes(message ?? "Protocol error");
        Buffer.BlockCopy(text, 0, packet, 28, Math.Min(95, text.Length));
        return packet;
    }

    internal static void WriteFixedText(byte[] data, int offset, int size, string text)
    {
        byte[] encoded = Encoding.ASCII.GetBytes(text ?? String.Empty);
        Buffer.BlockCopy(encoded, 0, data, offset, Math.Min(size - 1, encoded.Length));
    }

    internal static byte[] ReadPacket(NetworkStream stream)
    {
        byte[] header = ReadExact(stream, HeaderSize);
        uint size;
        byte[] packet;
        if (header == null || ReadUInt32(header, 0) != Magic ||
            ReadUInt16(header, 4) != Version)
        {
            return null;
        }
        size = ReadUInt32(header, 8);
        if (size < HeaderSize || size > 4096)
        {
            return null;
        }
        packet = new byte[size];
        Buffer.BlockCopy(header, 0, packet, 0, HeaderSize);
        if (size > HeaderSize)
        {
            byte[] body = ReadExact(stream, (int)size - HeaderSize);
            if (body == null)
            {
                return null;
            }
            Buffer.BlockCopy(body, 0, packet, HeaderSize, body.Length);
        }
        return packet;
    }

    internal static byte[] ReadExact(NetworkStream stream, int size)
    {
        byte[] data = new byte[size];
        int offset = 0;
        while (offset < size)
        {
            int count = stream.Read(data, offset, size - offset);
            if (count <= 0)
            {
                return null;
            }
            offset += count;
        }
        return data;
    }
}

internal sealed class ClientConnection
{
    internal uint Id;
    internal uint Role;
    internal string Name;
    internal uint ExecutableCrc;
    internal uint ModBuild;
    internal TcpClient Tcp;
    internal NetworkStream Stream;
    internal IPEndPoint StateEndpoint;
    internal readonly object SendLock = new object();
}

internal sealed class Coordinator : IDisposable
{
    private readonly object sync = new object();
    private readonly List<ClientConnection> clients = new List<ClientConnection>();
    private readonly Action<string> logger;
    private readonly uint sessionId;
    private TcpListener listener;
    private UdpClient discovery;
    private UdpClient state;
    private Thread acceptThread;
    private Thread discoveryThread;
    private Thread stateThread;
    private volatile bool stopping;
    private uint expectedExeCrc;
    private uint expectedModBuild;

    internal Coordinator(Action<string> logger)
    {
        this.logger = logger;
        sessionId = unchecked((uint)Environment.TickCount ^ (uint)DateTime.UtcNow.Ticks);
    }

    internal uint SessionId { get { return sessionId; } }

    internal int PlayerCount
    {
        get { lock (sync) { return clients.Count; } }
    }

    internal void Start()
    {
        listener = new TcpListener(IPAddress.Any, Wire.DiscoveryPort);
        listener.Start(2);
        discovery = new UdpClient(Wire.DiscoveryPort);
        discovery.EnableBroadcast = true;
        state = new UdpClient(Wire.StatePort);
        acceptThread = StartThread(AcceptLoop, "OpenXG2 LAN accept");
        discoveryThread = StartThread(DiscoveryLoop, "OpenXG2 LAN discovery");
        stateThread = StartThread(StateLoop, "OpenXG2 LAN state");
        Log("Server started on TCP/UDP " + Wire.DiscoveryPort +
            " and UDP " + Wire.StatePort + ".");
        Log("Coordinator IPv4 address(es): " + LocalIpv4Addresses());
    }

    private static string LocalIpv4Addresses()
    {
        List<string> addresses = new List<string>();
        try
        {
            IPAddress[] entries = Dns.GetHostEntry(Dns.GetHostName()).AddressList;
            foreach (IPAddress address in entries)
            {
                if (address.AddressFamily == AddressFamily.InterNetwork &&
                    !IPAddress.IsLoopback(address))
                    addresses.Add(address.ToString());
            }
        }
        catch (SocketException) { }
        return addresses.Count == 0 ? "use ipconfig" :
            string.Join(", ", addresses.ToArray());
    }

    private static Thread StartThread(ThreadStart action, string name)
    {
        Thread thread = new Thread(action);
        thread.IsBackground = true;
        thread.Name = name;
        thread.Start();
        return thread;
    }

    private void AcceptLoop()
    {
        while (!stopping)
        {
            try
            {
                TcpClient tcp = listener.AcceptTcpClient();
                Thread worker = new Thread(delegate() { HandleClient(tcp); });
                worker.IsBackground = true;
                worker.Start();
            }
            catch (SocketException)
            {
                if (!stopping) Log("TCP listener stopped unexpectedly.");
            }
            catch (ObjectDisposedException) { }
        }
    }

    private void DiscoveryLoop()
    {
        IPEndPoint source = new IPEndPoint(IPAddress.Any, 0);
        while (!stopping)
        {
            try
            {
                byte[] request = discovery.Receive(ref source);
                if (!Wire.IsValid(request) || Wire.ReadUInt16(request, 6) != Wire.Discover)
                    continue;
                byte[] offer = new byte[64];
                Wire.WriteHeader(offer, Wire.Offer, sessionId, 0, 0);
                Wire.WriteFixedText(offer, 24, 32, "OpenXG2 LAN Test");
                Wire.WriteUInt32(offer, 56, (uint)PlayerCount);
                Wire.WriteUInt32(offer, 60, 2);
                discovery.Send(offer, offer.Length, source);
            }
            catch (SocketException)
            {
                if (!stopping) Log("Discovery socket stopped unexpectedly.");
            }
            catch (ObjectDisposedException) { }
        }
    }

    private void StateLoop()
    {
        IPEndPoint source = new IPEndPoint(IPAddress.Any, 0);
        while (!stopping)
        {
            try
            {
                byte[] packet = state.Receive(ref source);
                uint clientId;
                ClientConnection sender;
                if (!Wire.IsValid(packet)) continue;
                clientId = Wire.ReadUInt32(packet, 20);
                lock (sync)
                {
                    sender = clients.Find(delegate(ClientConnection value) { return value.Id == clientId; });
                    if (sender == null) continue;
                    sender.StateEndpoint = source;
                    if (Wire.ReadUInt16(packet, 6) == Wire.Ping) continue;
                    foreach (ClientConnection client in clients)
                    {
                        if (client.Id != clientId && client.StateEndpoint != null)
                            state.Send(packet, packet.Length, client.StateEndpoint);
                    }
                }
            }
            catch (SocketException)
            {
                if (!stopping) Log("State relay stopped unexpectedly.");
            }
            catch (ObjectDisposedException) { }
        }
    }

    private void HandleClient(TcpClient tcp)
    {
        ClientConnection client = null;
        try
        {
            tcp.NoDelay = true;
            NetworkStream stream = tcp.GetStream();
            byte[] hello = Wire.ReadPacket(stream);
            uint exeCrc;
            uint modBuild;
            if (hello == null || Wire.ReadUInt16(hello, 6) != Wire.Hello || hello.Length != 56)
            {
                SendRaw(stream, Wire.ErrorPacket(sessionId, 1, "Invalid hello packet"));
                return;
            }
            exeCrc = Wire.ReadUInt32(hello, 24);
            modBuild = Wire.ReadUInt32(hello, 28);
            if (modBuild != Wire.ModBuild)
            {
                SendRaw(stream, Wire.ErrorPacket(sessionId, 4, "Unsupported mod build"));
                return;
            }
            lock (sync)
            {
                if (clients.Count >= 2)
                {
                    SendRaw(stream, Wire.ErrorPacket(sessionId, 2, "Session is full"));
                    return;
                }
                if (clients.Count == 0)
                {
                    expectedExeCrc = exeCrc;
                    expectedModBuild = modBuild;
                }
                else if (exeCrc != expectedExeCrc || modBuild != expectedModBuild)
                {
                    SendRaw(stream, Wire.ErrorPacket(sessionId, 3, "Game or mod build mismatch"));
                    return;
                }
                client = new ClientConnection();
                client.Id = (uint)(clients.Count + 1);
                client.Role = client.Id == 1 ? Wire.RoleHost : Wire.RoleGuest;
                client.Name = Encoding.ASCII.GetString(hello, 32, 24).TrimEnd('\0');
                client.ExecutableCrc = exeCrc;
                client.ModBuild = modBuild;
                client.Tcp = tcp;
                client.Stream = stream;
                clients.Add(client);
                SendWelcomeLocked();
            }
            Log(client.Name + " connected as " + (client.Role == 1 ? "HOST" : "GUEST") + ".");

            while (!stopping)
            {
                byte[] packet = Wire.ReadPacket(stream);
                if (packet == null) break;
                ushort type = Wire.ReadUInt16(packet, 6);
                if (type == Wire.Lobby)
                {
                    string reason;
                    if (TryValidateLobby(client, packet, out reason))
                        RelayControl(client, packet);
                    else
                        Log("Rejected lobby from " + RoleName(client.Role) + ": " + reason + ".");
                }
            }
        }
        catch (IOException) { }
        catch (SocketException) { }
        catch (ObjectDisposedException) { }
        finally
        {
            if (client != null)
                TearDownSession(client);
            try { tcp.Close(); } catch { }
        }
    }

    private void TearDownSession(ClientConnection trigger)
    {
        List<ClientConnection> retired;
        lock (sync)
        {
            if (!clients.Contains(trigger))
                return;
            retired = new List<ClientConnection>(clients);
            clients.Clear();
            expectedExeCrc = 0;
            expectedModBuild = 0;
        }

        foreach (ClientConnection client in retired)
        {
            if (client != trigger)
            {
                try { client.Tcp.Close(); } catch { }
            }
        }
        Log("Session reset after " + RoleName(trigger.Role) +
            " disconnect; both players must reconnect.");
    }

    private bool TryValidateLobby(
        ClientConnection sender,
        byte[] packet,
        out string reason)
    {
        uint hostScreen;
        uint hostCursor;
        uint hostEvent;
        uint hostSequence;
        uint guestScreen;
        uint guestCursor;
        uint guestAck;
        uint commandFlags;
        uint raceType;
        uint bikeId;
        uint ready;
        uint trackId;
        uint routeId;
        uint laps;
        uint aiEnabled;
        uint aiCount;
        uint difficulty;

        lock (sync)
        {
            if (!clients.Contains(sender))
                return RejectLobby("stale session sender", out reason);
        }
        if (packet.Length != Wire.LobbySize)
            return RejectLobby("wrong size", out reason);
        if (Wire.ReadUInt32(packet, 12) != sessionId)
            return RejectLobby("wrong session", out reason);
        if (Wire.ReadUInt32(packet, 20) != sender.Id)
            return RejectLobby("wrong client id", out reason);

        hostScreen = Wire.ReadUInt32(packet, Wire.LobbyHostScreenOffset);
        hostCursor = Wire.ReadUInt32(packet, Wire.LobbyHostCursorOffset);
        hostEvent = Wire.ReadUInt32(packet, Wire.LobbyHostEventOffset);
        hostSequence = Wire.ReadUInt32(packet, Wire.LobbyHostEventSequenceOffset);
        guestScreen = Wire.ReadUInt32(packet, Wire.LobbyGuestScreenOffset);
        guestCursor = Wire.ReadUInt32(packet, Wire.LobbyGuestCursorOffset);
        guestAck = Wire.ReadUInt32(packet, Wire.LobbyGuestAckSequenceOffset);
        commandFlags = Wire.ReadUInt32(packet, Wire.LobbyCommandFlagsOffset);
        raceType = Wire.ReadUInt32(packet, Wire.LobbyRaceTypeOffset);
        bikeId = Wire.ReadUInt32(packet, Wire.LobbyBikeIdOffset);
        ready = Wire.ReadUInt32(packet, Wire.LobbyReadyOffset);
        trackId = Wire.ReadUInt32(packet, Wire.LobbyTrackIdOffset);
        routeId = Wire.ReadUInt32(packet, Wire.LobbyRouteIdOffset);
        laps = Wire.ReadUInt32(packet, Wire.LobbyLapsOffset);
        aiEnabled = Wire.ReadUInt32(packet, Wire.LobbyAiEnabledOffset);
        aiCount = Wire.ReadUInt32(packet, Wire.LobbyAiCountOffset);
        difficulty = Wire.ReadUInt32(packet, Wire.LobbyDifficultyOffset);

        if (hostScreen > Wire.MenuLoading || guestScreen > Wire.MenuLoading)
            return RejectLobby("screen out of range", out reason);
        if (hostEvent > Wire.MenuEventBack)
            return RejectLobby("event out of range", out reason);
        if ((hostEvent == 0) != (hostSequence == 0))
            return RejectLobby("event/sequence mismatch", out reason);
        if ((commandFlags & Wire.MenuCommandStart) != 0 && hostSequence != 0)
            return RejectLobby("start combined with menu event", out reason);
        if (hostCursor > Wire.MaxCursor || guestCursor > Wire.MaxCursor)
            return RejectLobby("cursor out of range", out reason);
        if ((commandFlags & ~Wire.MenuCommandKnownMask) != 0)
            return RejectLobby("unknown command flags", out reason);
        if (bikeId > Wire.MaxBikeId)
            return RejectLobby("bike out of range", out reason);
        if (ready > 1 || aiEnabled > 1)
            return RejectLobby("boolean out of range", out reason);
        if (aiCount > Wire.MaxAiCount || difficulty > Wire.MaxDifficulty)
            return RejectLobby("race setup out of range", out reason);
        if (sender.Role == Wire.RoleHost && (laps == 0 || laps > 99))
            return RejectLobby("laps out of range", out reason);
        if (raceType > Wire.MaxRaceType || trackId > Wire.MaxTrackId ||
            routeId > Wire.MaxRouteId)
            return RejectLobby("selection out of range", out reason);

        if (sender.Role == Wire.RoleHost)
        {
            if (hostScreen < Wire.MenuWaiting)
                return RejectLobby("host screen is unknown", out reason);
            if (guestScreen != 0 || guestCursor != 0 || guestAck != 0)
                return RejectLobby("host supplied guest fields", out reason);
        }
        else if (sender.Role == Wire.RoleGuest)
        {
            if (guestScreen < Wire.MenuWaiting)
                return RejectLobby("guest screen is unknown", out reason);
            if (hostScreen != 0 || hostCursor != 0 || hostEvent != 0 ||
                hostSequence != 0 || commandFlags != 0 || raceType != 0 ||
                trackId != 0 || routeId != 0 || laps != 0 || aiEnabled != 0 ||
                aiCount != 0 || difficulty != 0)
                return RejectLobby("guest supplied host fields", out reason);
        }
        else
        {
            return RejectLobby("unknown role", out reason);
        }

        reason = null;
        return true;
    }

    private static bool RejectLobby(string value, out string reason)
    {
        reason = value;
        return false;
    }

    private static string RoleName(uint role)
    {
        return role == Wire.RoleHost ? "HOST" :
            role == Wire.RoleGuest ? "GUEST" : "UNKNOWN";
    }

    private void RelayControl(ClientConnection sender, byte[] packet)
    {
        lock (sync)
        {
            if (!clients.Contains(sender))
                return;
            foreach (ClientConnection client in clients)
            {
                if (client != sender)
                    SendClient(client, packet);
            }
        }
    }

    private void SendWelcomeLocked()
    {
        foreach (ClientConnection client in clients)
        {
            SendClient(client, Wire.WelcomePacket(
                sessionId, client.Id, client.Role, (uint)clients.Count));
        }
    }

    private static void SendRaw(NetworkStream stream, byte[] packet)
    {
        stream.Write(packet, 0, packet.Length);
        stream.Flush();
    }

    private static void SendClient(ClientConnection client, byte[] packet)
    {
        try
        {
            lock (client.SendLock) SendRaw(client.Stream, packet);
        }
        catch { }
    }

    private void Log(string text)
    {
        if (logger != null) logger(DateTime.Now.ToString("HH:mm:ss") + "  " + text);
    }

    public void Dispose()
    {
        if (stopping) return;
        stopping = true;
        try { listener.Stop(); } catch { }
        try { discovery.Close(); } catch { }
        try { state.Close(); } catch { }
        lock (sync)
        {
            foreach (ClientConnection client in clients)
                try { client.Tcp.Close(); } catch { }
            clients.Clear();
        }
    }
}

internal sealed class ServerWindow : Form
{
    private readonly Label status;
    private readonly ListBox log;
    private Coordinator coordinator;

    internal ServerWindow()
    {
        Text = "OpenXG2 LAN Coordinator";
        ClientSize = new Size(640, 390);
        MinimumSize = new Size(540, 330);
        BackColor = Color.FromArgb(14, 17, 25);
        ForeColor = Color.White;
        Font = new Font("Segoe UI", 9.5f);

        Label title = new Label();
        title.Text = "OPENXG2 LAN TEST SERVER";
        title.Font = new Font("Segoe UI", 17f, FontStyle.Bold);
        title.ForeColor = Color.FromArgb(130, 232, 245);
        title.AutoSize = true;
        title.Location = new Point(18, 16);
        Controls.Add(title);

        status = new Label();
        status.Text = "Starting...";
        status.AutoSize = true;
        status.Location = new Point(21, 58);
        Controls.Add(status);

        log = new ListBox();
        log.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
        log.Location = new Point(20, 88);
        log.Size = new Size(600, 270);
        log.BackColor = Color.FromArgb(7, 9, 14);
        log.ForeColor = Color.FromArgb(210, 220, 230);
        log.BorderStyle = BorderStyle.FixedSingle;
        Controls.Add(log);

        Shown += delegate { StartServer(); };
        FormClosed += delegate { if (coordinator != null) coordinator.Dispose(); };
    }

    private void StartServer()
    {
        try
        {
            coordinator = new Coordinator(AddLog);
            coordinator.Start();
            status.Text = "ONLINE  |  Waiting for two LAN players  |  Ports 27888-27889";
        }
        catch (Exception exception)
        {
            status.Text = "SERVER ERROR";
            AddLog(exception.Message);
        }
    }

    private void AddLog(string text)
    {
        if (InvokeRequired)
        {
            BeginInvoke(new Action<string>(AddLog), text);
            return;
        }
        log.Items.Add(text);
        log.TopIndex = log.Items.Count - 1;
    }
}

internal static class Program
{
    private static int RunSelfTest()
    {
        List<string> messages = new List<string>();
        Coordinator coordinator = null;
        TcpClient first = null;
        TcpClient second = null;
        TcpClient executableMismatch = null;
        TcpClient modBuildMismatch = null;
        TcpClient versionMismatch = null;
        try
        {
            TestLobbyWireContract();
            coordinator = new Coordinator(delegate(string value) { messages.Add(value); });
            coordinator.Start();
            Thread.Sleep(100);

            using (UdpClient discovery = new UdpClient(0))
            {
                discovery.Client.ReceiveTimeout = 1500;
                byte[] request = new byte[32];
                Wire.WriteHeader(request, Wire.Discover, 0, 1, 0);
                Wire.WriteUInt32(request, 24, 0x12345678);
                Wire.WriteUInt32(request, 28, Wire.ModBuild);
                discovery.Send(request, request.Length,
                    new IPEndPoint(IPAddress.Loopback, Wire.DiscoveryPort));
                IPEndPoint source = new IPEndPoint(IPAddress.Any, 0);
                byte[] offer = discovery.Receive(ref source);
                if (!Wire.IsValid(offer) || Wire.ReadUInt16(offer, 6) != Wire.Offer)
                    throw new InvalidOperationException("Discovery offer failed.");
            }

            modBuildMismatch = ConnectTestClientWithModBuild(
                "MOD-MISMATCH", 0x12345678, Wire.ModBuild - 1);
            byte[] modBuildError = Wire.ReadPacket(modBuildMismatch.GetStream());
            if (modBuildError == null || Wire.ReadUInt16(modBuildError, 6) != Wire.Error ||
                Wire.ReadUInt32(modBuildError, 24) != 4)
                throw new InvalidOperationException("Mismatched mod build was not rejected with error 4.");
            modBuildMismatch.Close();
            modBuildMismatch = null;
            if (coordinator.PlayerCount != 0)
                throw new InvalidOperationException("Rejected first client entered the session.");

            first = ConnectTestClient("HOST", 0x12345678);
            byte[] firstWelcome = Wire.ReadPacket(first.GetStream());
            AssertWelcome(firstWelcome, 1, Wire.RoleHost, 1, "First client was not host.");

            executableMismatch = ConnectTestClient("EXE-MISMATCH", 0x87654321);
            byte[] mismatchError = Wire.ReadPacket(executableMismatch.GetStream());
            if (mismatchError == null || Wire.ReadUInt16(mismatchError, 6) != Wire.Error)
                throw new InvalidOperationException("Mismatched executable was not rejected.");
            executableMismatch.Close();
            executableMismatch = null;

            versionMismatch = ConnectTestClientWithVersion("VERSION-1", 0x12345678, 1);
            byte[] versionError = Wire.ReadPacket(versionMismatch.GetStream());
            if (versionError == null || Wire.ReadUInt16(versionError, 6) != Wire.Error)
                throw new InvalidOperationException("Mismatched protocol version was not rejected.");
            versionMismatch.Close();
            versionMismatch = null;

            second = ConnectTestClient("GUEST", 0x12345678);
            byte[] secondWelcome = Wire.ReadPacket(second.GetStream());
            AssertWelcome(secondWelcome, 2, Wire.RoleGuest, 2, "Second client was not guest.");
            byte[] hostUpdate = Wire.ReadPacket(first.GetStream());
            AssertWelcome(hostUpdate, 1, Wire.RoleHost, 2,
                "Host did not receive peer update.");

            TestLobbyRelay(first, second, coordinator.SessionId);
            TestStateRelay(coordinator.SessionId);
            TestSessionTeardownAndReconnect(coordinator, ref first, ref second);

            Console.WriteLine("OpenXG2 LAN server self-test passed.");
            Console.WriteLine("Discovery, build checks, roles, lobby, and UDP relay are working.");
            return 0;
        }
        catch (Exception exception)
        {
            Console.Error.WriteLine("OpenXG2 LAN server self-test failed: " + exception.Message);
            return 1;
        }
        finally
        {
            if (first != null) first.Close();
            if (second != null) second.Close();
            if (executableMismatch != null) executableMismatch.Close();
            if (modBuildMismatch != null) modBuildMismatch.Close();
            if (versionMismatch != null) versionMismatch.Close();
            if (coordinator != null) coordinator.Dispose();
        }
    }

    private static void AssertWelcome(
        byte[] packet,
        uint clientId,
        uint role,
        uint players,
        string message)
    {
        if (packet == null || Wire.ReadUInt16(packet, 6) != Wire.Welcome ||
            Wire.ReadUInt32(packet, 20) != clientId ||
            Wire.ReadUInt32(packet, 24) != role ||
            Wire.ReadUInt32(packet, 28) != players)
            throw new InvalidOperationException(message);
    }

    private static void TestSessionTeardownAndReconnect(
        Coordinator coordinator,
        ref TcpClient host,
        ref TcpClient guest)
    {
        host.Close();
        host = null;
        WaitForPlayerCount(coordinator, 0);
        AssertDisconnected(guest, "Guest remained connected after host disconnect.");
        guest.Close();
        guest = null;

        host = ConnectTestClient("HOST-RECONNECT", 0x12345678);
        AssertWelcome(Wire.ReadPacket(host.GetStream()), 1, Wire.RoleHost, 1,
            "Reconnect host did not receive ID 1/HOST.");
        guest = ConnectTestClient("GUEST-RECONNECT", 0x12345678);
        AssertWelcome(Wire.ReadPacket(guest.GetStream()), 2, Wire.RoleGuest, 2,
            "Reconnect guest did not receive ID 2/GUEST.");
        AssertWelcome(Wire.ReadPacket(host.GetStream()), 1, Wire.RoleHost, 2,
            "Reconnect host did not receive the two-player update.");
        if (coordinator.PlayerCount != 2)
            throw new InvalidOperationException("Reconnect session did not contain exactly two clients.");
    }

    private static void WaitForPlayerCount(Coordinator coordinator, int expected)
    {
        DateTime deadline = DateTime.UtcNow.AddSeconds(2);
        while (DateTime.UtcNow < deadline)
        {
            if (coordinator.PlayerCount == expected)
                return;
            Thread.Sleep(10);
        }
        throw new InvalidOperationException("Coordinator session teardown timed out.");
    }

    private static void AssertDisconnected(TcpClient client, string message)
    {
        NetworkStream stream = client.GetStream();
        stream.ReadTimeout = 1000;
        try
        {
            byte[] packet = Wire.ReadPacket(stream);
            if (packet != null)
                throw new InvalidOperationException(message);
        }
        catch (IOException exception)
        {
            throw new InvalidOperationException(message, exception);
        }
    }

    private static void TestLobbyWireContract()
    {
        if (Wire.HeaderSize != 24 ||
            Wire.LobbySize != 96 ||
            Wire.LobbyHostScreenOffset != 24 ||
            Wire.LobbyHostCursorOffset != 28 ||
            Wire.LobbyHostEventOffset != 32 ||
            Wire.LobbyHostEventSequenceOffset != 36 ||
            Wire.LobbyGuestScreenOffset != 40 ||
            Wire.LobbyGuestCursorOffset != 44 ||
            Wire.LobbyGuestAckSequenceOffset != 48 ||
            Wire.LobbySetupRevisionOffset != 52 ||
            Wire.LobbyCommandFlagsOffset != 56 ||
            Wire.LobbyRaceTypeOffset != 60 ||
            Wire.LobbyBikeIdOffset != 64 ||
            Wire.LobbyReadyOffset != 68 ||
            Wire.LobbyTrackIdOffset != 72 ||
            Wire.LobbyRouteIdOffset != 76 ||
            Wire.LobbyLapsOffset != 80 ||
            Wire.LobbyAiEnabledOffset != 84 ||
            Wire.LobbyAiCountOffset != 88 ||
            Wire.LobbyDifficultyOffset != 92)
            throw new InvalidOperationException("Lobby wire layout contract changed.");
    }

    private static void TestLobbyRelay(TcpClient host, TcpClient guest, uint session)
    {
        byte[] malformed = new byte[Wire.HeaderSize];
        Wire.WriteHeader(malformed, Wire.Lobby, session, 6, 1);
        host.GetStream().Write(malformed, 0, malformed.Length);

        byte[] hostUnknown = CreateLobby(session, 7, 1);
        host.GetStream().Write(hostUnknown, 0, hostUnknown.Length);

        SendInvalidLobbyField(host, session, 8, Wire.LobbyHostScreenOffset, Wire.MenuLoading + 1);
        SendInvalidLobbyField(host, session, 9, Wire.LobbyHostEventOffset, Wire.MenuEventBack + 1);
        byte[] eventWithoutSequence = CreateHostLobby(session, 10, 1);
        Wire.WriteUInt32(eventWithoutSequence, Wire.LobbyHostEventOffset, Wire.MenuEventRight);
        host.GetStream().Write(eventWithoutSequence, 0, eventWithoutSequence.Length);
        byte[] sequenceWithoutEvent = CreateHostLobby(session, 11, 1);
        Wire.WriteUInt32(sequenceWithoutEvent, Wire.LobbyHostEventSequenceOffset, 1);
        host.GetStream().Write(sequenceWithoutEvent, 0, sequenceWithoutEvent.Length);
        byte[] startWithEvent = CreateHostLobby(session, 12, 1);
        Wire.WriteUInt32(startWithEvent, Wire.LobbyHostEventOffset, Wire.MenuEventRight);
        Wire.WriteUInt32(startWithEvent, Wire.LobbyHostEventSequenceOffset, 1);
        Wire.WriteUInt32(startWithEvent, Wire.LobbyCommandFlagsOffset, Wire.MenuCommandStart);
        host.GetStream().Write(startWithEvent, 0, startWithEvent.Length);
        SendInvalidLobbyField(host, session, 13, Wire.LobbyHostCursorOffset, Wire.MaxCursor + 1);
        SendInvalidLobbyField(host, session, 14, Wire.LobbyCommandFlagsOffset,
            Wire.MenuCommandKnownMask + 1);
        SendInvalidLobbyField(host, session, 15, Wire.LobbyBikeIdOffset, Wire.MaxBikeId + 1);
        SendInvalidLobbyField(host, session, 16, Wire.LobbyReadyOffset, 2);
        SendInvalidLobbyField(host, session, 17, Wire.LobbyAiEnabledOffset, 2);
        SendInvalidLobbyField(host, session, 18, Wire.LobbyAiCountOffset, Wire.MaxAiCount + 1);
        SendInvalidLobbyField(host, session, 19, Wire.LobbyDifficultyOffset,
            Wire.MaxDifficulty + 1);
        SendInvalidLobbyField(host, session, 20, Wire.LobbyLapsOffset, 0);
        SendInvalidLobbyField(host, session, 21, Wire.LobbyLapsOffset, 100);
        SendInvalidLobbyField(host, session, 22, Wire.LobbyRaceTypeOffset,
            Wire.MaxRaceType + 1);
        SendInvalidLobbyField(host, session, 23, Wire.LobbyTrackIdOffset,
            Wire.MaxTrackId + 1);
        SendInvalidLobbyField(host, session, 24, Wire.LobbyRouteIdOffset,
            Wire.MaxRouteId + 1);

        byte[] wrongSession = CreateHostLobby(session + 1, 25, 1);
        host.GetStream().Write(wrongSession, 0, wrongSession.Length);

        byte[] wrongClient = CreateHostLobby(session, 26, 2);
        host.GetStream().Write(wrongClient, 0, wrongClient.Length);

        byte[] hostForgedGuest = CreateHostLobby(session, 27, 1);
        Wire.WriteUInt32(hostForgedGuest, Wire.LobbyGuestScreenOffset, Wire.MenuRaceType);
        host.GetStream().Write(hostForgedGuest, 0, hostForgedGuest.Length);

        byte[] lobby = CreateHostLobby(session, 28, 1);
        Wire.WriteUInt32(lobby, Wire.LobbyHostScreenOffset, Wire.MenuRaceType);
        Wire.WriteUInt32(lobby, Wire.LobbyHostEventOffset, Wire.MenuEventRight);
        Wire.WriteUInt32(lobby, Wire.LobbyHostEventSequenceOffset, 7);
        Wire.WriteUInt32(lobby, Wire.LobbySetupRevisionOffset, 3);
        Wire.WriteUInt32(lobby, Wire.LobbyLapsOffset, 3);
        host.GetStream().Write(lobby, 0, lobby.Length);
        host.GetStream().Flush();

        byte[] relayed = Wire.ReadPacket(guest.GetStream());
        if (relayed == null || relayed.Length != Wire.LobbySize ||
            Wire.ReadUInt16(relayed, 6) != Wire.Lobby ||
            Wire.ReadUInt32(relayed, Wire.LobbyHostScreenOffset) != Wire.MenuRaceType ||
            Wire.ReadUInt32(relayed, Wire.LobbyHostEventOffset) != Wire.MenuEventRight ||
            Wire.ReadUInt32(relayed, Wire.LobbyHostEventSequenceOffset) != 7 ||
            Wire.ReadUInt32(relayed, Wire.LobbySetupRevisionOffset) != 3)
            throw new InvalidOperationException("Semantic lobby relay failed.");

        byte[] guestUnknown = CreateLobby(session, 29, 2);
        guest.GetStream().Write(guestUnknown, 0, guestUnknown.Length);

        byte[] guestForgery = CreateGuestLobby(session, 30, 2);
        Wire.WriteUInt32(guestForgery, Wire.LobbyHostScreenOffset, Wire.MenuRaceType);
        guest.GetStream().Write(guestForgery, 0, guestForgery.Length);
        guest.GetStream().Flush();
        AssertNoPacket(host, "Guest-forged host fields were relayed.");

        byte[] guestLobby = CreateGuestLobby(session, 31, 2);
        Wire.WriteUInt32(guestLobby, Wire.LobbyGuestScreenOffset, 9);
        Wire.WriteUInt32(guestLobby, Wire.LobbyGuestCursorOffset, 4);
        Wire.WriteUInt32(guestLobby, Wire.LobbyGuestAckSequenceOffset, 7);
        Wire.WriteUInt32(guestLobby, Wire.LobbySetupRevisionOffset, 3);
        Wire.WriteUInt32(guestLobby, Wire.LobbyBikeIdOffset, 4);
        Wire.WriteUInt32(guestLobby, Wire.LobbyReadyOffset, 1);
        guest.GetStream().Write(guestLobby, 0, guestLobby.Length);
        guest.GetStream().Flush();

        byte[] guestRelayed = Wire.ReadPacket(host.GetStream());
        if (guestRelayed == null ||
            Wire.ReadUInt32(guestRelayed, Wire.LobbyGuestScreenOffset) != 9 ||
            Wire.ReadUInt32(guestRelayed, Wire.LobbyGuestAckSequenceOffset) != 7 ||
            Wire.ReadUInt32(guestRelayed, Wire.LobbyBikeIdOffset) != 4 ||
            Wire.ReadUInt32(guestRelayed, Wire.LobbyReadyOffset) != 1)
            throw new InvalidOperationException("Valid guest lobby packet was not relayed.");
    }

    private static byte[] CreateLobby(uint session, uint sequence, uint clientId)
    {
        byte[] packet = new byte[Wire.LobbySize];
        Wire.WriteHeader(packet, Wire.Lobby, session, sequence, clientId);
        return packet;
    }

    private static byte[] CreateHostLobby(uint session, uint sequence, uint clientId)
    {
        byte[] packet = CreateLobby(session, sequence, clientId);
        Wire.WriteUInt32(packet, Wire.LobbyHostScreenOffset, Wire.MenuWaiting);
        return packet;
    }

    private static byte[] CreateGuestLobby(uint session, uint sequence, uint clientId)
    {
        byte[] packet = CreateLobby(session, sequence, clientId);
        Wire.WriteUInt32(packet, Wire.LobbyGuestScreenOffset, Wire.MenuWaiting);
        return packet;
    }

    private static void SendInvalidLobbyField(
        TcpClient sender,
        uint session,
        uint sequence,
        int offset,
        uint value)
    {
        byte[] packet = CreateHostLobby(session, sequence, 1);
        Wire.WriteUInt32(packet, offset, value);
        sender.GetStream().Write(packet, 0, packet.Length);
    }

    private static void AssertNoPacket(TcpClient client, string message)
    {
        NetworkStream stream = client.GetStream();
        stream.ReadTimeout = 250;
        try
        {
            byte[] packet = Wire.ReadPacket(stream);
            if (packet != null)
                throw new InvalidOperationException(message);
        }
        catch (IOException)
        {
        }
        finally
        {
            stream.ReadTimeout = Timeout.Infinite;
        }
    }

    private static void TestStateRelay(uint session)
    {
        using (UdpClient host = new UdpClient(0))
        using (UdpClient guest = new UdpClient(0))
        {
            host.Client.ReceiveTimeout = 1500;
            byte[] hostPing = new byte[Wire.HeaderSize];
            byte[] guestPing = new byte[Wire.HeaderSize];
            byte[] input = new byte[32];
            IPEndPoint server = new IPEndPoint(IPAddress.Loopback, Wire.StatePort);
            IPEndPoint source = new IPEndPoint(IPAddress.Any, 0);
            Wire.WriteHeader(hostPing, Wire.Ping, session, 1, 1);
            Wire.WriteHeader(guestPing, Wire.Ping, session, 1, 2);
            host.Send(hostPing, hostPing.Length, server);
            guest.Send(guestPing, guestPing.Length, server);
            Thread.Sleep(75);
            Wire.WriteHeader(input, Wire.Input, session, 2, 2);
            Wire.WriteUInt32(input, 24, 77);
            input[28] = 0x34;
            input[29] = 0x12;
            guest.Send(input, input.Length, server);
            byte[] relayed = host.Receive(ref source);
            if (!Wire.IsValid(relayed) || Wire.ReadUInt16(relayed, 6) != Wire.Input ||
                Wire.ReadUInt32(relayed, 20) != 2)
                throw new InvalidOperationException("UDP state relay failed.");
        }
    }

    private static TcpClient ConnectTestClient(string name, uint crc)
    {
        TcpClient tcp = new TcpClient();
        tcp.Connect(IPAddress.Loopback, Wire.DiscoveryPort);
        byte[] hello = new byte[56];
        Wire.WriteHeader(hello, Wire.Hello, 0, 1, 0);
        Wire.WriteUInt32(hello, 24, crc);
        Wire.WriteUInt32(hello, 28, Wire.ModBuild);
        Wire.WriteFixedText(hello, 32, 24, name);
        tcp.GetStream().Write(hello, 0, hello.Length);
        return tcp;
    }

    private static TcpClient ConnectTestClientWithVersion(
        string name,
        uint crc,
        ushort version)
    {
        TcpClient tcp = new TcpClient();
        tcp.Connect(IPAddress.Loopback, Wire.DiscoveryPort);
        byte[] hello = new byte[56];
        Wire.WriteHeader(hello, Wire.Hello, 0, 1, 0);
        Wire.WriteUInt16(hello, 4, version);
        Wire.WriteUInt32(hello, 24, crc);
        Wire.WriteUInt32(hello, 28, Wire.ModBuild);
        Wire.WriteFixedText(hello, 32, 24, name);
        tcp.GetStream().Write(hello, 0, hello.Length);
        return tcp;
    }

    private static TcpClient ConnectTestClientWithModBuild(
        string name,
        uint crc,
        uint modBuild)
    {
        TcpClient tcp = new TcpClient();
        tcp.Connect(IPAddress.Loopback, Wire.DiscoveryPort);
        byte[] hello = new byte[56];
        Wire.WriteHeader(hello, Wire.Hello, 0, 1, 0);
        Wire.WriteUInt32(hello, 24, crc);
        Wire.WriteUInt32(hello, 28, modBuild);
        Wire.WriteFixedText(hello, 32, 24, name);
        tcp.GetStream().Write(hello, 0, hello.Length);
        return tcp;
    }

    [STAThread]
    private static int Main(string[] args)
    {
        if (args.Length > 0 && args[0].Equals("--self-test", StringComparison.OrdinalIgnoreCase))
            return RunSelfTest();
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new ServerWindow());
        return 0;
    }
}
