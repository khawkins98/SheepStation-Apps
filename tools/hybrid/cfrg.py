"""Parser, verifier, and explicit-length patcher for Apple 'cfrg' ID 0 resources."""
from __future__ import annotations

from dataclasses import dataclass
import struct


CFRG_HEADER_LEN = 32
CFRG_MEMBER_FIXED_LEN = 42
CFRG_VERSION = 1
ARCH_PWPC = b"pwpc"
USAGE_APPLICATION = 1
WHERE_DATA_FORK = 1
K_WHOLE_FORK = 0


@dataclass(frozen=True)
class CfrgMember:
    byte_offset: int
    member_size: int
    architecture: bytes
    update_level: int
    current_version: int
    old_def_version: int
    app_stack_size: int
    app_subfolder_id: int
    usage: int
    where: int
    offset: int
    length: int
    space_id: int
    fork_kind: int
    extension_count: int
    name: bytes


def parse_cfrg(data: bytes) -> tuple[int, list[CfrgMember]]:
    """Parse an Apple Code Fragment Resource ('cfrg' ID 0) with strict bounds checking."""
    if len(data) < CFRG_HEADER_LEN:
        raise ValueError(f"cfrg resource truncated: {len(data)} < {CFRG_HEADER_LEN}")
    version = struct.unpack_from(">I", data, 8)[0]
    member_count = struct.unpack_from(">I", data, 28)[0]
    if version != CFRG_VERSION:
        raise ValueError(f"Unsupported cfrg version: {version}")
    if member_count == 0:
        raise ValueError("cfrg has zero members")

    pos = CFRG_HEADER_LEN
    members: list[CfrgMember] = []
    for i in range(member_count):
        if pos + CFRG_MEMBER_FIXED_LEN > len(data):
            raise ValueError(f"cfrg member {i} truncated header")
        (
            arch,
            update_level,
            current_version,
            old_def_version,
            app_stack_size,
            app_subfolder_id,
            usage,
            where,
            offset,
            length,
            space_id,
            fork_kind,
            extension_count,
            member_size,
        ) = struct.unpack_from(">4sIIIIhBBIIIHHH", data, pos)
        if member_size < CFRG_MEMBER_FIXED_LEN + 1:
            raise ValueError(f"cfrg member {i} invalid memberSize: {member_size}")
        if pos + member_size > len(data):
            raise ValueError(f"cfrg member {i} extends past resource end")
        name_len = data[pos + CFRG_MEMBER_FIXED_LEN]
        if CFRG_MEMBER_FIXED_LEN + 1 + name_len > member_size:
            raise ValueError(f"cfrg member {i} Pascal name exceeds memberSize")
        name = bytes(data[pos + CFRG_MEMBER_FIXED_LEN + 1 : pos + CFRG_MEMBER_FIXED_LEN + 1 + name_len])
        members.append(
            CfrgMember(
                byte_offset=pos,
                member_size=member_size,
                architecture=bytes(arch),
                update_level=update_level,
                current_version=current_version,
                old_def_version=old_def_version,
                app_stack_size=app_stack_size,
                app_subfolder_id=app_subfolder_id,
                usage=usage,
                where=where,
                offset=offset,
                length=length,
                space_id=space_id,
                fork_kind=fork_kind,
                extension_count=extension_count,
                name=name,
            )
        )
        pos += member_size
    if pos != len(data):
        raise ValueError(f"cfrg trailing bytes: consumed {pos}, resource length {len(data)}")
    return version, members


def _select_app_member(members: list[CfrgMember]) -> CfrgMember:
    apps = [m for m in members if m.architecture == ARCH_PWPC and m.usage == USAGE_APPLICATION]
    if len(apps) != 1:
        raise ValueError(f"Expected exactly 1 pwpc application cfrg member, found {len(apps)}")
    member = apps[0]
    if member.where != WHERE_DATA_FORK:
        raise ValueError(
            f"Unsupported cfrg locator where={member.where} (expected kDataForkCFragLocator=1)"
        )
    if member.offset != 0:
        raise ValueError(f"Unsupported cfrg data fork offset={member.offset} (expected 0)")
    return member


def patch_cfrg_length(data: bytes, pef_length: int) -> bytes:
    """Return a copy of 'cfrg' ID 0 with codeLength patched to exact nonzero pef_length."""
    if pef_length <= 0 or pef_length > 0xFFFFFFFF:
        raise ValueError(f"Invalid PEF length for cfrg patch: {pef_length}")
    _, members = parse_cfrg(data)
    member = _select_app_member(members)
    out = bytearray(data)
    # Field offsets within member: arch(4) + 4*u32(16) + i16(2) + 2*u8(2) + offset(4) = 28.
    struct.pack_into(">I", out, member.byte_offset + 28, pef_length)
    return bytes(out)


def verify_cfrg(data: bytes, pef_length: int) -> CfrgMember:
    """Verify 'cfrg' ID 0 has an explicit nonzero codeLength equal to pef_length."""
    _, members = parse_cfrg(data)
    member = _select_app_member(members)
    if member.length == K_WHOLE_FORK:
        raise ValueError("cfrg codeLength is kWholeFork (0); explicit PEF length required")
    if member.length != pef_length:
        raise ValueError(
            f"cfrg codeLength mismatch: manifest/PEF has {pef_length}, cfrg has {member.length}"
        )
    return member
