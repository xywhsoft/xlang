"""Adapt known C signatures in old packages to xlang's fixed-width integer ABI."""
import hashlib
import re

# Only reviewed function definitions are eligible. Both digests refer to bytes
# in the package, so re-exporting an already prepared group is a no-op.
INT64_INPUTS = {
    "ntp": (
        "746ed97856277378d625b4096d85d18b3a893f7d489bce5e56b841e336221f63",
        "78e520a68fe1722eb3415d6418de569e7d9f669b2ffeff3bf3c5507d2f61bcfa",
    ),
    "coap": (
        "9f1148c5c51b6887164727340b4ce3bb8c9833909536135bfa61cf656b822de7",
        "92793ef580fc5e252e5413387044c4d23f43ce37218874455088db85ba0ab7fa",
    ),
    "mdns": (
        "25b4fcce3735fea74a6d9b3ba6d198d93a5defc3ff3175cf69ee4a0fcf4e8e2f",
        "c82f2ff051a1c19635ee4e0e4f518ae287fa6bd02bb516ad5c8107af9311106e",
    ),
    "ftp": (
        "ecbb4cdd4db0d6e7475fdce078d6759fd4b1e6a577210fbe3caca9244ff6162f",
        "1d35cb09275274693da0f76957e76fc96cbf1ec77dee2284bf32637e4ba5ca2f",
    ),
    "canbus": (
        "c32c6559357368d05a009718a72c151c085c51f44224dcf72058d8dc9940762a",
        "e157954d74ee2b53d996ff9d3736d146eddce627fb53d1dbace3660e71d22416",
    ),
    "nsq": (
        "92003d8d0a1b6b50337ce8aee1b3365ab70100a87b0d44c74ea640e864491037",
        "5e0067ffc4f4b3910cc70fc5061ab6e537559f45e0829ef364dad0e1b6286142",
    ),
    "prometheus": (
        "eb25594b38be9732266a3cd1b79d9e28f54164470f55b7faf590fa67cb0d4db6",
        "363e88f9d544ed05f11e2a496bdb3dd5a40cbcc89543ea35668e74c7cfaf0c88",
    ),
    "influxdb": (
        "89382b7b6ec1afcdf82b73da0e0ac3e92ba42657cc17dd9205c2fa9acbbc8b93",
        "225edd9c30840de4fb0b42dc0cf81224626a9eaf9901846c7ede03c1fd8ae9eb",
    ),
    "etcd": (
        "ad1972be42d94b7250dcfe8d42559def832372b6db92cb92e2b5b8ab1bad6118",
        "effa3a8466b0fcb1b40338f9c43a316274afc08e420d207e09b532b1933cba40",
    ),
    "html5": (
        "84914532cae544a6eed44a4d107e036770c79b8e5391c5cdbd70f9a26f8b0c75",
        "ea7dddb6d3744d5cda9b87d0207b0c920de8a86392335949a83b9b7c1a7df66d",
    ),
}

SIGNATURE = re.compile(
    r"^(?:long long|int|bool|const char ?\*|void ?\*|char ?\*) *x[a-z\d_]+\([^\n)]*\) *\{",
    re.MULTILINE,
)


def adapt_int64(name, path):
    original, converted = INT64_INPUTS[name]
    source = path.read_bytes()
    identity = hashlib.sha256(source).hexdigest()
    if identity == converted:
        return
    if identity != original:
        raise ValueError(f"unknown {name} ABI source, review its int64_t signatures")
    text = source.decode("utf-8-sig").replace("\r\n", "\n")
    text = SIGNATURE.sub(lambda m: m.group().replace("long long", "int64_t"), text)
    # A variadic %lld still takes long long, even on LP64 targets.
    if name == "influxdb":
        text = text.replace("fields, timestamp);", "fields, (long long)timestamp);")
        text = text.replace('"%s=%lldi", key, value);', '"%s=%lldi", key, (long long)value);')
    payload = ("#include <stdint.h>\n" + text).encode("utf8")
    if hashlib.sha256(payload).hexdigest() != converted:
        raise ValueError(f"unexpected {name} ABI adapter output")
    path.write_bytes(payload)
