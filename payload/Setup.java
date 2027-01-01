import java.io.IOException;
import java.io.InputStream;
import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class Setup {
    private static final String MANIFEST = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";

    public static void main(String[] args) throws IOException {
        String version = args[0];
        Path folder = Files.createDirectories(Path.of(args[1]));

        String entry = "\"id\"\\s*:\\s*\"" + Pattern.quote(version) + "\"[^}]*?\"url\"\\s*:\\s*\"([^\"]+)\"";
        String details = read(find(read(MANIFEST), entry));

        String client = "\"client\"\\s*:\\s*\\{\\s*\"sha1\"\\s*:\\s*\"\\w+\"\\s*,\\s*\"size\"\\s*:\\s*\\d+\\s*,\\s*\"url\"\\s*:\\s*\"([^\"]+)\"";
        download(find(details, client), folder.resolve("client.jar"));

        Matcher library = Pattern.compile("https://libraries\\.minecraft\\.net/[^\"]+\\.jar").matcher(details);
        while (library.find()) {
            String url = library.group();
            download(url, folder.resolve(url.substring(url.lastIndexOf('/') + 1)));
        }
    }

    private static String find(String text, String pattern) {
        Matcher matcher = Pattern.compile(pattern).matcher(text);
        if (!matcher.find()) throw new IllegalStateException("Not found in Mojang metadata: " + pattern);
        return matcher.group(1);
    }

    private static String read(String url) throws IOException {
        try (InputStream in = URI.create(url).toURL().openStream()) {
            return new String(in.readAllBytes(), StandardCharsets.UTF_8);
        }
    }

    private static void download(String url, Path target) throws IOException {
        if (Files.exists(target)) return;
        System.out.println("Downloading " + target.getFileName());
        Path partial = target.resolveSibling(target.getFileName() + ".part");
        try (InputStream in = URI.create(url).toURL().openStream()) {
            Files.copy(in, partial, StandardCopyOption.REPLACE_EXISTING);
        }
        Files.move(partial, target, StandardCopyOption.REPLACE_EXISTING);
    }
}
