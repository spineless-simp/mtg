import java.lang.classfile.*;
import java.lang.classfile.instruction.InvokeInstruction;
import java.lang.constant.*;
import java.lang.instrument.*;
import java.security.*;
import java.util.*;
import java.nio.ByteBuffer;
import java.nio.file.*;
import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;

/**
 * Private match JVM only. Redirect XMage's UUID factory calls to a keyed
 * stream so object identity and hash-based iteration survive reconstruction.
 * Never change randomness in authentication, transport, or the Java runtime.
 */
public final class ReplayIds {
    private static Mac mac;
    private static long ordinal;
    public static synchronized UUID next() {
        var bytes=ByteBuffer.wrap(mac.doFinal(ByteBuffer.allocate(8).putLong(++ordinal).array()));
        return new UUID((bytes.getLong() & ~0xf000L)|0x4000L,
                        (bytes.getLong() & 0x3fffffffffffffffL)|0x8000000000000000L);
    }
    public static void premain(String ignored, Instrumentation instrumentation) throws Exception {
        mac=Mac.getInstance("HmacSHA256");
        mac.init(new SecretKeySpec(Files.readAllBytes(Path.of("identities.key")),"HmacSHA256"));
        var cf=ClassFile.of();
        var owner=ClassDesc.of("ReplayIds");
        var signature=MethodTypeDesc.of(ClassDesc.of("java.util.UUID"));
        var transform=ClassTransform.transformingMethodBodies((builder,element)->{
            if(element instanceof InvokeInstruction call && call.opcode()==Opcode.INVOKESTATIC
                    && call.name().equalsString("randomUUID") && call.owner().asInternalName().equals("java/util/UUID"))
                builder.invokestatic(owner,"next",signature);
            else builder.with(element);
        });
        instrumentation.addTransformer(new ClassFileTransformer(){
            @Override public byte[] transform(ClassLoader loader,String path,Class<?> redef,
                                               ProtectionDomain domain,byte[] bytes){
                if(path==null || !path.startsWith("mage/"))return null;
                if(!new String(bytes,java.nio.charset.StandardCharsets.ISO_8859_1).contains("randomUUID"))return null;
                return cf.transformClass(cf.parse(bytes),transform);
            }
        });
    }
}
