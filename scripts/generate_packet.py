import os
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

INFO = b"ESWDP-v1 ECIES P-256 HKDF-SHA256 AES-256-GCM"

def encrypt(dev_pub: bytes, plaintext: bytes, aad: bytes = b"") -> bytes:
    peer = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), dev_pub)
    eph = ec.generate_private_key(ec.SECP256R1())
    eph_pub = eph.public_key().public_bytes(
        serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)

    shared = eph.exchange(ec.ECDH(), peer)              # X, 32 B
    key = HKDF(hashes.SHA256(), 32, salt=eph_pub + dev_pub, info=INFO).derive(shared)

    nonce = os.urandom(12)
    return eph_pub + nonce + AESGCM(key).encrypt(nonce, plaintext, aad)  # ct||tag

if __name__ == "__main__":
    dev_pub = bytes.fromhex("0418baae24eb4b5c1cbcaf2402c0df75882e972750d3cf5b14aca954138b484ce3924446cb50d840473f4b6c5b7526daf120761ae74fe8ff0d3868eee7e5aee87a")
    pkt = encrypt(dev_pub, b"Klopsik spi")
    print(pkt.hex())
    print(len(pkt.hex())/2)