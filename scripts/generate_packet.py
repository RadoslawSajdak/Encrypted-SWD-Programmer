import os
from enum import IntEnum
import struct
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

INFO = b"ESWDP-v1 ECIES P-256 HKDF-SHA256 AES-256-GCM"
DATA_CHUNK_SIZE = 64
class PacketId(IntEnum):
    CMD_ACK = 0
    CMD_PUBKEY = 1
    CMD_DATA = 2

    def to_bytes(self, length: int = 1, byteorder: str = "little") -> bytes:
        return int(self).to_bytes(length, byteorder)

    def __bytes__(self) -> bytes:
        return self.to_bytes()

class EncryptedProgrammer:
    def __init__(self, clientPubkey, packetSize = 103):
        if type(clientPubkey) is bytes:
            self._clientPubkey = clientPubkey
        else:
            try:
                self._clientPubkey = bytes.fromhex(clientPubkey)
            except:
                raise(ValueError)
        self._packetSize = packetSize
        self._privKey =  ec.generate_private_key(ec.SECP256R1())
        self._pubKey = self._privKey.public_key().public_bytes(
                    serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)

    def dataPacket(self,
                    version,
                    sub_cmd,
                    idx,
                    cnt,
                    addr,
                    data :bytes) -> bytes:
        if len(data) > DATA_CHUNK_SIZE:
            raise ValueError(f"chunk too large ({len(data)} > {DATA_CHUNK_SIZE})")
        cmd = bytes(PacketId.CMD_DATA)
        hdr = struct.pack("<BBHHI", version, sub_cmd, idx, cnt, addr)
        nonce, encrypted = self.encrypt(data.ljust(DATA_CHUNK_SIZE, b'\0'), hdr)
        return cmd + nonce + hdr + encrypted


    def pubKeyPacket(self):
        result = bytes(PacketId.CMD_PUBKEY) + self._pubKey
        return result + b'\0' *(self._packetSize - len(result))

    def encrypt(self, plaintext: bytes, aad: bytes = b"") -> bytes:
        peer = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), self._clientPubkey)
        
        shared = self._privKey.exchange(ec.ECDH(), peer)              # X, 32 B
        key = HKDF(hashes.SHA256(), 32, salt=self._pubKey + self._clientPubkey, info=INFO).derive(shared)

        nonce = os.urandom(12)
        return nonce, AESGCM(key).encrypt(nonce, plaintext, aad)  # ct||tag



if __name__ == "__main__":
    dev = EncryptedProgrammer("049e785e0ab4f3f0a106b555d3967c3fa7b6eeb4579201f3b6a22aca0d1a079d127c4df72e512c6aa863a68286ae7cd376c8c71ebe1af2d49d1b60e115337049ae")
    print("PubKey packet: ", dev.pubKeyPacket().hex())
    print("Enc data: ", dev.dataPacket(7, 7, 0, 1, 0, b"Klopsik skacze na skakance").hex())
