package fixture;

/** Second (String,String)-constructed holder like 1.4.7 ServerData; must not be mistaken for Session. */
public final class ServerData {
    private final String name;
    private final String address;

    public ServerData(String name, String address) {
        this.name = name;
        this.address = address;
    }

    public String getName() {
        return name;
    }

    public String getAddress() {
        return address;
    }
}
