package b.engine;

import org.jni_zero.JNINamespace;
import org.jni_zero.NativeMethods;

import org.chromium.build.annotations.NullMarked;

@JNINamespace("engine")
@NullMarked
public final class Curves {
    private Curves() {}

    public static byte[] signPublic(byte[] seed) {
        return there(CurvesJni.get().signPublic(seed));
    }
    public static byte[] sign(byte[] seed, byte[] data) {
        return there(CurvesJni.get().sign(seed, data));
    }

    public static boolean signed(byte[] key, byte[] mark, byte[] data) {
        return CurvesJni.get().signed(key, mark, data);
    }
    public static byte[] boxPublic(byte[] seed) {
        return there(CurvesJni.get().boxPublic(seed));
    }

    public static byte[] wrap(byte[] key) {
        return there(CurvesJni.get().wrap(key));
    }
    public static byte[] unwrap(byte[] seed, byte[] start) {
        return there(CurvesJni.get().unwrap(seed, start));
    }

    private static byte[] there(byte[] d) {
        if (d.length == 0) throw new IllegalArgumentException("not a key");
        return d;
    }

    @NativeMethods
    interface Natives {
        byte[] signPublic(byte[] seed);
        byte[] sign(byte[] seed, byte[] data);
        boolean signed(byte[] key, byte[] mark, byte[] data);
        byte[] boxPublic(byte[] seed);
        byte[] wrap(byte[] key);
        byte[] unwrap(byte[] seed, byte[] start);
    }
}
