#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/csma-module.h"
#include "ns3/applications-module.h"
#include "ns3/netanim-module.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("SAOKD_Protocol");

// --- PROTOCOL CONSTANTS ---
const uint32_t SIZE_MSG_INIT     = 137; // Phase 1: CA -> Server
const uint32_t SIZE_MSG_NOTIFY   = 137; // Phase 2: Server -> CB
const uint32_t SIZE_MSG_ACCEPT   = 97;  // Phase 2: CB -> Server
const uint32_t SIZE_MSG_KEYMAT   = 313; // Phase 3: Key Material (Share + Context)
const uint32_t SIZE_MSG_EXCHANGE = 60;  // Phase 5: Peer-to-Peer Exchange

// --- PROCESSING DELAYS ---
const Time DELAY_HASH_COMMIT    = MicroSeconds(100);
const Time DELAY_SERVER_COMPUTE = MicroSeconds(500);
const Time DELAY_CLIENT_UNBLIND = MicroSeconds(500);
const Time DELAY_FINAL_DERIVE   = MicroSeconds(350);

enum SaokdMessageType {
    MSG_INIT = 1,
    MSG_NOTIFY,
    MSG_ACCEPT,
    MSG_KEYMAT,
    MSG_P2P_EXCHANGE
};

class SaokdHeader : public Header {
public:
    SaokdHeader () : m_type (0) {}
    void SetType (uint8_t type) { m_type = type; }
    uint8_t GetType (void) const { return m_type; }
    static TypeId GetTypeId (void) {
        static TypeId tid = TypeId ("ns3::SaokdHeader")
            .SetParent<Header> ()
            .AddConstructor<SaokdHeader> ();
        return tid;
    }
    virtual TypeId GetInstanceTypeId (void) const { return GetTypeId (); }
    virtual void Print (std::ostream &os) const { os << "type=" << (int)m_type; }
    virtual uint32_t GetSerializedSize (void) const { return 1; }
    virtual void Serialize (Buffer::Iterator start) const { start.WriteU8 (m_type); }
    virtual uint32_t Deserialize (Buffer::Iterator start) { m_type = start.ReadU8 (); return 1; }
private:
    uint8_t m_type;
};

// --- GLOBAL VARIABLES ---
Ptr<Socket> serverSocket;
Ptr<Socket> clientASocket;
Ptr<Socket> clientBSocket;
Ipv4Address ipA, ipB, ipServer;
uint16_t port = 8888;

// --- FORWARD DECLARATIONS ---
void ClientReceiveKeyMat (Ptr<Socket> mySocket, Ptr<Socket> peerSocket, Ipv4Address peerIp);
void ReceiveP2PExchange (Ptr<Socket> socket);
void ServerProcessAndDistribute ();
void ClientBReceiveNotify (Ptr<Socket> socket);

// --- MAIN LOGIC (Helper) ---
// We call this manually from the wrappers below
void ProcessPacket (Ptr<Socket> socket, std::string nodeName)
{
    Ptr<Packet> packet;
    Address from;
    while ((packet = socket->RecvFrom (from))) {
        SaokdHeader header;
        packet->RemoveHeader (header);
        
        switch (header.GetType()) {
            case MSG_INIT:
                NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Server] Received Init from A. Forwarding Notify to B.");
                {
                    Ptr<Packet> p = Create<Packet> (SIZE_MSG_NOTIFY);
                    SaokdHeader h; h.SetType (MSG_NOTIFY);
                    p->AddHeader (h);
                    serverSocket->SendTo (p, 0, InetSocketAddress (ipB, port));
                }
                break;
            case MSG_NOTIFY:
                ClientBReceiveNotify (socket);
                break;
            case MSG_ACCEPT:
                ServerProcessAndDistribute ();
                break;
            case MSG_KEYMAT:
                if (nodeName == "ClientA") ClientReceiveKeyMat (socket, clientASocket, ipB);
                else ClientReceiveKeyMat (socket, clientBSocket, ipA);
                break;
            case MSG_P2P_EXCHANGE:
                ReceiveP2PExchange(socket);
                break;
        }
    }
}

// --- WRAPPER FUNCTIONS (THE FIX) ---
// These match "void(Ptr<Socket>)" exactly, so MakeCallback will not fail.

void ReceiveA (Ptr<Socket> socket) {
    ProcessPacket(socket, "ClientA");
}

void ReceiveB (Ptr<Socket> socket) {
    ProcessPacket(socket, "ClientB");
}

void ReceiveServer (Ptr<Socket> socket) {
    ProcessPacket(socket, "Server");
}

// --- SPECIFIC HANDLERS ---
void ReceiveP2PExchange (Ptr<Socket> socket)
{
    NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Client] Received Peer Ciphertext. Verifying...");
    Simulator::Schedule (DELAY_FINAL_DERIVE, []() {
        NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Client] *** SESSION KEY ESTABLISHED ***");
    });
}

void ClientReceiveKeyMat (Ptr<Socket> mySocket, Ptr<Socket> peerSocket, Ipv4Address peerIp)
{
    NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Client] Received KeyMat. Unblinding...");
    Simulator::Schedule (DELAY_CLIENT_UNBLIND, [mySocket, peerIp]() {
        NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Client] Sending Encrypted Entropy to Peer.");
        Ptr<Packet> p = Create<Packet> (SIZE_MSG_EXCHANGE);
        SaokdHeader h; h.SetType (MSG_P2P_EXCHANGE);
        p->AddHeader (h);
        mySocket->SendTo (p, 0, InetSocketAddress (peerIp, port));
    });
}

void ServerProcessAndDistribute ()
{
    NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Server] Received Accept. Computing Masks...");
    Simulator::Schedule (DELAY_SERVER_COMPUTE, []() {
        NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Server] Distributing Key Material.");
        
        Ptr<Packet> pA = Create<Packet> (SIZE_MSG_KEYMAT);
        SaokdHeader hA; hA.SetType (MSG_KEYMAT);
        pA->AddHeader (hA);
        serverSocket->SendTo (pA, 0, InetSocketAddress (ipA, port));

        Ptr<Packet> pB = Create<Packet> (SIZE_MSG_KEYMAT);
        SaokdHeader hB; hB.SetType (MSG_KEYMAT);
        pB->AddHeader (hB);
        serverSocket->SendTo (pB, 0, InetSocketAddress (ipB, port));
    });
}

void ClientBReceiveNotify (Ptr<Socket> socket)
{
    NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Client B] Received Notify.");
    Simulator::Schedule (DELAY_HASH_COMMIT, [socket]() {
        NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Client B] Sending Accept.");
        Ptr<Packet> p = Create<Packet> (SIZE_MSG_ACCEPT);
        SaokdHeader h; h.SetType (MSG_ACCEPT);
        p->AddHeader (h);
        socket->SendTo (p, 0, InetSocketAddress (ipServer, port));
    });
}

void StartProtocol (Ptr<Socket> socket)
{
    NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Client A] Starting Session Init...");
    Simulator::Schedule (DELAY_HASH_COMMIT, [socket]() {
        NS_LOG_UNCOND (Simulator::Now ().GetSeconds () << "s \t[Client A] Sending Init.");
        Ptr<Packet> p = Create<Packet> (SIZE_MSG_INIT);
        SaokdHeader h; h.SetType (MSG_INIT);
        p->AddHeader (h);
        socket->SendTo (p, 0, InetSocketAddress (ipServer, port));
    });
}

int main (int argc, char *argv[])
{
    Time::SetResolution (Time::NS);
    
    NodeContainer nodes;
    nodes.Create (3);
    
    CsmaHelper csma;
    csma.SetChannelAttribute ("DataRate", StringValue ("250kbps"));
    csma.SetChannelAttribute ("Delay", TimeValue (MilliSeconds (2)));
    
    NetDeviceContainer devices = csma.Install (nodes);
    
    InternetStackHelper stack;
    stack.Install (nodes);
    
    Ipv4AddressHelper address;
    address.SetBase ("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign (devices);
    
    ipA = interfaces.GetAddress (0);
    ipServer = interfaces.GetAddress (1);
    ipB = interfaces.GetAddress (2);
    
    TypeId tid = TypeId::LookupByName ("ns3::UdpSocketFactory");
    
    // --- SETUP USING SIMPLE WRAPPERS (No extra args!) ---
    
    clientASocket = Socket::CreateSocket (nodes.Get (0), tid);
    clientASocket->Bind (InetSocketAddress (ipA, port));
    clientASocket->SetRecvCallback (MakeCallback (&ReceiveA));
    
    serverSocket = Socket::CreateSocket (nodes.Get (1), tid);
    serverSocket->Bind (InetSocketAddress (ipServer, port));
    serverSocket->SetRecvCallback (MakeCallback (&ReceiveServer));
    
    clientBSocket = Socket::CreateSocket (nodes.Get (2), tid);
    clientBSocket->Bind (InetSocketAddress (ipB, port));
    clientBSocket->SetRecvCallback (MakeCallback (&ReceiveB));
    
    // --- ANIMATION ---
    AnimationInterface anim ("saokd-animation4.xml");
    anim.SetConstantPosition (nodes.Get(0), 10.0, 50.0);
    anim.SetConstantPosition (nodes.Get(1), 50.0, 20.0);
    anim.SetConstantPosition (nodes.Get(2), 90.0, 50.0);
    
    anim.UpdateNodeDescription (nodes.Get(0), "Client A");
    anim.UpdateNodeDescription (nodes.Get(1), "Honest-But-Curious Server");
    anim.UpdateNodeDescription (nodes.Get(2), "Client B");
    anim.EnablePacketMetadata (true);

    Simulator::Schedule (Seconds (1.0), &StartProtocol, clientASocket);
    
    NS_LOG_UNCOND ("--- SAOKD Simulation Start ---");
    Simulator::Run ();
    Simulator::Destroy ();
    return 0;
}