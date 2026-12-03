import { useCallback, useEffect, useRef, useState } from "react";
import { socialApi } from "./api";

type PeerSignalPayload = Record<string, unknown>;

export interface VoiceChatState {
  micOn: boolean;
  connectedPeers: number;
  error: string | null;
  toggleMic: () => Promise<void>;
}

const ICE_SERVERS: RTCIceServer[] = [
  { urls: "stun:stun.l.google.com:19302" },
  { urls: "stun:stun1.l.google.com:19302" },
];

export function useVoiceChat({
  enabled,
  sessionId,
  myUserId,
  peerIds,
  micEnabled,
  micVolume,
  voiceVolume,
  voiceActivation,
  noiseSuppression,
  echoCancellation,
}: {
  enabled: boolean;
  sessionId: string | null;
  myUserId: number | null;
  peerIds: number[];
  micEnabled: boolean;
  micVolume: number;
  voiceVolume: number;
  voiceActivation: boolean;
  noiseSuppression: boolean;
  echoCancellation: boolean;
}): VoiceChatState {
  const [micOn, setMicOn] = useState(false);
  const [connectedPeers, setConnectedPeers] = useState(0);
  const [error, setError] = useState<string | null>(null);
  const streamRef = useRef<MediaStream | null>(null);
  const peersRef = useRef<Map<number, RTCPeerConnection>>(new Map());
  const audioRef = useRef<Map<number, HTMLAudioElement>>(new Map());
  const peerIdsRef = useRef(peerIds);
  const micOnRef = useRef(false);
  const enabledRef = useRef(enabled);
  const voiceActivationRef = useRef(voiceActivation);

  peerIdsRef.current = peerIds;
  enabledRef.current = enabled;
  voiceActivationRef.current = voiceActivation;

  const closePeer = useCallback((peerId: number) => {
    peersRef.current.get(peerId)?.close();
    peersRef.current.delete(peerId);
    const audio = audioRef.current.get(peerId);
    if (audio) {
      audio.pause();
      audio.srcObject = null;
      audio.remove();
    }
    audioRef.current.delete(peerId);
  }, []);

  const stopVoice = useCallback(() => {
    for (const peerId of [...peersRef.current.keys()]) closePeer(peerId);
    streamRef.current?.getTracks().forEach((track) => track.stop());
    streamRef.current = null;
    micOnRef.current = false;
    setMicOn(false);
    setConnectedPeers(0);
  }, [closePeer]);

  const setMicTracks = useCallback((on: boolean) => {
    micOnRef.current = on;
    for (const track of streamRef.current?.getAudioTracks() ?? []) {
      track.enabled = on;
    }
    setMicOn(on);
  }, []);

  const ensureStream = useCallback(async () => {
    if (streamRef.current) return streamRef.current;
    if (!navigator.mediaDevices?.getUserMedia) {
      throw new Error("Микрофон недоступен в этом браузере");
    }
    const stream = await navigator.mediaDevices.getUserMedia({
      audio: {
        noiseSuppression,
        echoCancellation,
        autoGainControl: true,
      },
      video: false,
    });
    streamRef.current = stream;
    setMicTracks(voiceActivationRef.current);
    return stream;
  }, [echoCancellation, noiseSuppression, setMicTracks]);

  const ensurePeer = useCallback((peerId: number) => {
    if (!sessionId || !myUserId || peerId === myUserId) return null;
    const existing = peersRef.current.get(peerId);
    if (existing) return existing;
    const peer = new RTCPeerConnection({ iceServers: ICE_SERVERS });
    peersRef.current.set(peerId, peer);

    peer.onicecandidate = (event) => {
      if (!event.candidate || !sessionId) return;
      const candidate = JSON.parse(JSON.stringify(event.candidate)) as Record<string, unknown>;
      void socialApi.sendVoiceSignal(sessionId, peerId, "ice", candidate);
    };
    peer.ontrack = (event) => {
      const stream = event.streams[0];
      let audio = audioRef.current.get(peerId);
      if (!audio) {
        audio = document.createElement("audio");
        audio.autoplay = true;
        audioRef.current.set(peerId, audio);
      }
      audio.srcObject = stream;
      audio.volume = Math.max(0, Math.min(1, voiceVolume / 100));
    };
    peer.onconnectionstatechange = () => {
      if (peer.connectionState === "connected") setConnectedPeers(peersRef.current.size);
      if (peer.connectionState === "failed" || peer.connectionState === "closed") closePeer(peerId);
    };
    peer.onnegotiationneeded = () => {
      if (!sessionId || !myUserId || myUserId >= peerId || peer.signalingState !== "stable") return;
      void (async () => {
        const offer = await peer.createOffer();
        await peer.setLocalDescription(offer);
        const offerPayload = JSON.parse(JSON.stringify(offer)) as PeerSignalPayload;
        await socialApi.sendVoiceSignal(sessionId, peerId, "offer", offerPayload);
      })();
    };

    for (const track of streamRef.current?.getAudioTracks() ?? []) {
      peer.addTrack(track, streamRef.current!);
    }
    return peer;
  }, [closePeer, myUserId, sessionId, voiceVolume]);

  const toggleMic = useCallback(async () => {
    if (!enabledRef.current || !sessionId || micVolume <= 0 || !micEnabled) {
      setError("Голосовой чат отключён в настройках");
      return;
    }
    try {
      setError(null);
      await ensureStream();
      setMicTracks(!micOnRef.current);
      if (!micOnRef.current) return;
      for (const [peerId, peer] of peersRef.current) {
        const stream = streamRef.current;
        if (!stream) continue;
        if (peer.getSenders().some((sender) => sender.track?.kind === "audio")) continue;
        for (const track of stream.getAudioTracks()) peer.addTrack(track, stream);
        if (peerId > (myUserId ?? 0)) {
          // onnegotiationneeded handles the renegotiation offer.
        }
      }
    } catch (err: unknown) {
      setError(err instanceof Error ? err.message : "Не удалось включить микрофон");
    }
  }, [ensureStream, micEnabled, micVolume, sessionId, setMicTracks]);

  useEffect(() => {
    if (!enabled || !sessionId || !myUserId || micVolume <= 0 || !micEnabled) {
      stopVoice();
      return;
    }
    if (voiceActivation) {
      void ensureStream().catch((err: unknown) => {
        setError(err instanceof Error ? err.message : "Не удалось включить микрофон");
      });
    }
  }, [enabled, sessionId, myUserId, micVolume, micEnabled, voiceActivation, ensureStream, stopVoice]);

  useEffect(() => {
    if (!enabled || !sessionId || !myUserId) return;
    let cancelled = false;

    const syncPeers = async () => {
      for (const peerId of peerIdsRef.current) {
        if (peerId === myUserId) continue;
        const peer = ensurePeer(peerId);
        if (peer && myUserId < peerId && peer.signalingState === "stable") {
          if (!peer.localDescription) {
            try {
              const offer = await peer.createOffer();
              await peer.setLocalDescription(offer);
              const offerPayload = JSON.parse(JSON.stringify(offer)) as PeerSignalPayload;
              await socialApi.sendVoiceSignal(sessionId, peerId, "offer", offerPayload);
            } catch (err: unknown) {
              if (!cancelled) setError(err instanceof Error ? err.message : "Не удалось создать голосовое соединение");
            }
          }
        }
      }
      for (const peerId of [...peersRef.current.keys()]) {
        if (!peerIdsRef.current.includes(peerId)) closePeer(peerId);
      }
    };

    const poll = async () => {
      try {
        const signals = await socialApi.getVoiceSignals(sessionId);
        for (const signal of signals) {
          if (cancelled) return;
          let peer = ensurePeer(signal.fromUserId);
          if (!peer) continue;
          if (signal.type === "offer") {
            await peer.setRemoteDescription(signal.payload as unknown as RTCSessionDescriptionInit);
            const answer = await peer.createAnswer();
            await peer.setLocalDescription(answer);
            const answerPayload = JSON.parse(JSON.stringify(answer)) as PeerSignalPayload;
            await socialApi.sendVoiceSignal(sessionId, signal.fromUserId, "answer", answerPayload);
          } else if (signal.type === "answer") {
            if (peer.signalingState === "have-local-offer") {
              await peer.setRemoteDescription(signal.payload as unknown as RTCSessionDescriptionInit);
            }
          } else if (signal.type === "ice") {
            await peer.addIceCandidate(signal.payload as unknown as RTCIceCandidateInit);
          }
        }
      } catch (err: unknown) {
        if (!cancelled) setError(err instanceof Error ? err.message : "Голосовой signaling недоступен");
      }
    };

    void syncPeers();
    const peerTimer = window.setInterval(() => void syncPeers(), 1500);
    const signalTimer = window.setInterval(() => void poll(), 500);
    return () => {
      cancelled = true;
      window.clearInterval(peerTimer);
      window.clearInterval(signalTimer);
    };
  }, [enabled, sessionId, myUserId, micEnabled, micVolume, ensurePeer, ensureStream, closePeer]);

  useEffect(() => {
    for (const audio of audioRef.current.values()) {
      audio.volume = Math.max(0, Math.min(1, voiceVolume / 100));
    }
  }, [voiceVolume]);

  useEffect(() => {
    return () => stopVoice();
  }, [stopVoice]);

  return { micOn, connectedPeers, error, toggleMic };
}
