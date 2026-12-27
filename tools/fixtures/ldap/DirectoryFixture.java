import com.unboundid.ldap.listener.InMemoryDirectoryServer;
import com.unboundid.ldap.listener.InMemoryDirectoryServerConfig;
import com.unboundid.ldap.listener.InMemoryListenerConfig;
import com.unboundid.ldap.sdk.Entry;
import com.unboundid.ldap.sdk.OperationType;
import com.unboundid.util.ssl.KeyStoreKeyManager;
import com.unboundid.util.ssl.SSLUtil;
import java.net.InetAddress;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.HashSet;

// Isolated LDAPS server. Read the backing directory directly after xlang closes its sessions.
public final class DirectoryFixture {
    private static final String BASE = "dc=xl,dc=test";
    private static final String PEOPLE = "ou=people," + BASE;

    public static void main(String[] args) throws Exception {
        var config = new InMemoryDirectoryServerConfig(BASE);
        config.addAdditionalBindCredentials("cn=writer," + BASE, Files.readString(Path.of("fixture.key")));
        config.setAuthenticationRequiredOperationTypes(OperationType.ADD, OperationType.DELETE,
                OperationType.MODIFY, OperationType.SEARCH);
        config.setMaxSizeLimit(100);
        var keys = new KeyStoreKeyManager("store.p12", Files.readString(Path.of("store.key")).toCharArray(), "PKCS12", null);
        var ssl = new SSLUtil(keys, null);
        config.setListenerConfigs(InMemoryListenerConfig.createLDAPSConfig("test",
                InetAddress.getByName("127.0.0.1"), 0, ssl.createSSLServerSocketFactory(), ssl.createSSLSocketFactory()));
        try (var server = new InMemoryDirectoryServer(config)) {
            server.add("dn: " + BASE, "objectClass: domain", "dc: xl");
            server.add("dn: " + PEOPLE, "objectClass: organizationalUnit", "ou: people");
            server.add("dn: uid=sample," + PEOPLE, "objectClass: inetOrgPerson",
                       "uid: sample", "sn: Fixture", "cn: Example", "mail: sample@xl.test");
            server.startListening();
            System.out.println("READY " + server.getListenPort());
            System.out.flush();
            if (System.in.read() != 'v') return;
            for (String mode : new String[]{"jit", "aot"}) {
                Entry item = server.getEntry("uid=" + mode + "," + PEOPLE);
                var expected = new HashSet<>(Arrays.asList(mode + "@xl.test", mode + "+home@xl.test"));
                if (item == null || !("张 " + mode).equals(item.getAttributeValue("cn"))
                        || !"已保存".equals(item.getAttributeValue("description"))
                        || !expected.equals(new HashSet<>(Arrays.asList(item.getAttributeValues("mail"))))
                        || !Arrays.equals(item.getAttributeValueBytes("jpegPhoto"), new byte[]{0, 1, (byte)255, 0})
                        || server.getEntry("uid=old-" + mode + "," + PEOPLE) != null) {
                    throw new IllegalStateException("Unexpected LDAP content for " + mode);
                }
            }
            System.out.println("VERIFIED");
        }
    }
}
