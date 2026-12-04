/* Host XRT compiles this symbol in its own implementation unit. */
XRT_API xnetudppacket* __xrtNetUdpReceiveWait(
	xnetudp* pUdp,
	double iDeadline,
	xcancel* pCancel
);
