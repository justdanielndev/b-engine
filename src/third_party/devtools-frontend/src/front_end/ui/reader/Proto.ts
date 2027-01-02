function varint(data: Uint8Array, at: number): [bigint, number] {
  let value = 0n;
  for (let shift = 0n; at < data.length && shift < 70n; shift += 7n) {
    const byte = data[at++];
    value |= BigInt(byte & 127) << shift;
    if (byte < 128) {
      return [BigInt.asUintN(64, value), at];
    }
  }
  throw new Error('number');
}

function words(data: Uint8Array): string|null {
  try {
    const text = new TextDecoder('utf-8', {fatal: true}).decode(data);
    return /[\x00-\x08\x0e-\x1f]/.test(text) ? null : text;
  } catch {
    return null;
  }
}

function message(data: Uint8Array, deep: number): string {
  const fields = new Map<number, string[]>();
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  let at = 0;
  while (at < data.length) {
    const [tag, next] = varint(data, at);
    at = next;
    const field = Number(tag >> 3n);
    if (!field || field > 536870911) {
      throw new Error('field');
    }
    let value: string;
    switch (Number(tag & 7n)) {
      case 0: {
        const [number, end] = varint(data, at);
        at = end;
        value = String(BigInt.asIntN(64, number));
        break;
      }
      case 1: {
        const real = view.getFloat64(at, true);
        value = Number.isFinite(real) && Math.abs(real) > 1e-9 && Math.abs(real) < 1e15 ? String(real) :
                                                                                         String(view.getBigInt64(at, true));
        at += 8;
        break;
      }
      case 5: {
        const real = view.getFloat32(at, true);
        value = Number.isFinite(real) && Math.abs(real) > 1e-6 && Math.abs(real) < 1e9 ? String(+real.toPrecision(7)) :
                                                                                       String(view.getInt32(at, true));
        at += 4;
        break;
      }
      case 2: {
        const [size, begin] = varint(data, at);
        const end = begin + Number(size);
        if (end > data.length) {
          throw new Error('size');
        }
        const part = data.subarray(begin, end);
        at = end;
        const text = words(part);
        let inner: string|null = null;
        if (part.length && deep < 20 && (text === null || part[0] < 32)) {
          try {
            inner = message(part, deep + 1);
          } catch {
          }
        }
        value = inner ?? JSON.stringify(text ?? [...part].map(one => one.toString(16).padStart(2, '0')).join(' '));
        break;
      }
      default:
        throw new Error('kind');
    }
    const have = fields.get(field);
    have ? have.push(value) : fields.set(field, [value]);
  }
  return `{${
      [...fields].map(([field, values]) => `"${field}":${values.length > 1 ? `[${values.join(',')}]` : values[0]}`).join(',')}}`;
}

export function fromProto(data: Uint8Array): string|null {
  try {
    return data.length ? message(data, 0) : null;
  } catch {
    return null;
  }
}

export function fromGrpc(data: Uint8Array): string|null {
  const out: string[] = [];
  let at = 0;
  while (at + 5 <= data.length) {
    const flag = data[at];
    const size = new DataView(data.buffer, data.byteOffset + at + 1, 4).getUint32(0);
    const part = data.subarray(at + 5, at + 5 + size);
    if (part.length < size || ![0, 1, 128].includes(flag)) {
      return null;
    }
    if (flag === 128) {
      const lines = (words(part) ?? '').split(/\r?\n/).filter(Boolean).map(line => {
        const cut = line.indexOf(':');
        return `${JSON.stringify(line.slice(0, cut))}:${JSON.stringify(line.slice(cut + 1).trim())}`;
      });
      out.push(`"trailers":{${lines.join(',')}}`);
    } else {
      out.push(`"message${out.length ? ' ' + (out.length + 1) : ''}":${flag ? '"packed"' : fromProto(part) ?? '{}'}`);
    }
    at += 5 + size;
  }
  return out.length && at === data.length ? `{${out.join(',')}}` : null;
}
