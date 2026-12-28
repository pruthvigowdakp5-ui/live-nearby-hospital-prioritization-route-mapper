/*
 * Nearby Hospital Prioritization & Route Mapper (Pure C Web Server)
 *
 * Compile (Linux / macOS):
 *   gcc hospital_mapper.c -o hospital_mapper
 *   ./hospital_mapper
 *
 * Compile (Windows / MinGW):
 *   gcc hospital_mapper.c -o hospital_mapper.exe -lws2_32
 *   hospital_mapper.exe
 *
 * Then open: http://localhost:8080
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #define CLOSE_SOCKET(s) closesocket(s)
  typedef int socklen_t;
#else
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <unistd.h>
  #define CLOSE_SOCKET(s) close(s)
#endif

#define PORT 8080
#define MAX_NODES 9
#define MAX_HOSPITALS 5
#define INF 999999
#define BUFFER_SIZE 65536

/* Represents one city intersection on the map */
typedef struct {
    int id;
    const char *name;
    int x; /* SVG X coordinate */
    int y; /* SVG Y coordinate */
} Node;

/* Represents a hospital attached to a map node */
typedef struct {
    int id;
    const char *name;
    int node_id;
    int available_beds;
    int has_icu; /* 1 = Yes, 0 = No */
    int rating;  /* 1 to 5 */
    int distance_km;
    int path[MAX_NODES];
    int path_len;
    double priority_score;
} Hospital;

/* City intersections (9 nodes) */
static Node city_nodes[MAX_NODES] = {
    {0, "Central Square", 120,  90},
    {1, "North Gate",     340,  70},
    {2, "West Market",    100, 220},
    {3, "City Park",      320, 210},
    {4, "Tech Hub",       540, 120},
    {5, "River Bridge",   140, 350},
    {6, "University Rd",  360, 340},
    {7, "South Station",  550, 290},
    {8, "East Heights",   560, 400}
};

/* Road distances (in km) between intersections; 0 means no direct road */
static int road_graph[MAX_NODES][MAX_NODES] = {
    /*  0  1  2  3  4  5  6  7  8 */
    {   0, 4, 3, 5, 0, 0, 0, 0, 0 }, /* 0: Central Square */
    {   4, 0, 0, 3, 5, 0, 0, 0, 0 }, /* 1: North Gate */
    {   3, 0, 0, 4, 0, 4, 0, 0, 0 }, /* 2: West Market */
    {   5, 3, 4, 0, 4, 0, 3, 0, 0 }, /* 3: City Park */
    {   0, 5, 0, 4, 0, 0, 0, 3, 0 }, /* 4: Tech Hub */
    {   0, 0, 4, 0, 0, 0, 4, 0, 0 }, /* 5: River Bridge */
    {   0, 0, 0, 3, 0, 4, 0, 4, 5 }, /* 6: University Rd */
    {   0, 0, 0, 0, 3, 0, 4, 0, 2 }, /* 7: South Station */
    {   0, 0, 0, 0, 0, 0, 5, 2, 0 }  /* 8: East Heights */
};

/* Creates a fresh list of 5 hospitals (resetting before each calculation) */
static void init_hospitals(Hospital h[MAX_HOSPITALS], int scenario) {
    h[0] = (Hospital){0, "St. Jude General",    1, 6,  1, 5, INF, {0}, 0, 0.0};
    h[1] = (Hospital){1, "Metro Care Clinic",   2, 2,  0, 3, INF, {0}, 0, 0.0};
    h[2] = (Hospital){2, "Apex Trauma Center",  4, 9,  1, 5, INF, {0}, 0, 0.0};
    h[3] = (Hospital){3, "Greenwood Medical",   6, 4,  1, 4, INF, {0}, 0, 0.0};
    h[4] = (Hospital){4, "Harbor Urgent Care",  7, 1,  0, 3, INF, {0}, 0, 0.0};

    /* Optional capacity scenarios for classroom demonstration */
    if (scenario == 1) {
        /* ER Surge: closest clinic fills up */
        h[1].available_beds = 0;
        h[4].available_beds = 0;
    } else if (scenario == 2) {
        /* ICU Shortage: only one trauma center has open ICU capacity */
        h[0].has_icu = 0;
        h[2].available_beds = 3;
    }
}

/*
 * Dijkstra's Shortest Path Algorithm on the adjacency matrix.
 * Computes shortest distance from `start_node` to `target_node` and records
 * the exact sequence of nodes in `out_path` (`out_len` steps).
 */
static int dijkstra_path(int start_node, int target_node, int out_path[MAX_NODES], int *out_len) {
    int dist[MAX_NODES];
    int visited[MAX_NODES];
    int parent[MAX_NODES];

    if (start_node == target_node) {
        out_path[0] = start_node;
        *out_len = 1;
        return 0;
    }

    for (int i = 0; i < MAX_NODES; i++) {
        dist[i] = INF;
        visited[i] = 0;
        parent[i] = -1;
    }
    dist[start_node] = 0;

    for (int count = 0; count < MAX_NODES - 1; count++) {
        int u = -1;
        int min_d = INF;

        for (int v = 0; v < MAX_NODES; v++) {
            if (!visited[v] && dist[v] < min_d) {
                min_d = dist[v];
                u = v;
            }
        }

        if (u == -1 || u == target_node) break;
        visited[u] = 1;

        for (int v = 0; v < MAX_NODES; v++) {
            int weight = road_graph[u][v];
            if (!visited[v] && weight > 0 && dist[u] != INF && dist[u] + weight < dist[v]) {
                dist[v] = dist[u] + weight;
                parent[v] = u;
            }
        }
    }

    if (dist[target_node] == INF) {
        *out_len = 0;
        return INF;
    }

    /* Reconstruct path backwards from target_node to start_node */
    int rev[MAX_NODES];
    int rev_count = 0;
    int curr = target_node;
    while (curr != -1) {
        rev[rev_count++] = curr;
        curr = parent[curr];
    }

    *out_len = rev_count;
    for (int i = 0; i < rev_count; i++) {
        out_path[i] = rev[rev_count - 1 - i];
    }

    return dist[target_node];
}

/*
 * Priority Score Calculation (higher score = better recommendation).
 * Balances shortest travel distance against bed availability, ICU capability,
 * hospital rating, and patient triage severity (1=Low, 2=Medium, 3=Critical).
 */
static double compute_priority(const Hospital *h, int severity) {
    double score = 100.0;

    /* Distance penalty scales with severity */
    double dist_weight = (severity == 3) ? 9.0 : (severity == 2) ? 7.0 : 5.5;
    score -= h->distance_km * dist_weight;

    /* Bed availability bonus or zero-bed penalty */
    if (h->available_beds <= 0) {
        score -= 60.0;
    } else {
        double bed_cap = (h->available_beds > 8) ? 8.0 : (double)h->available_beds;
        score += bed_cap * 3.0;
    }

    /* ICU capability matters most for Critical (3) and Medium (2) cases */
    if (h->has_icu) {
        score += (severity == 3) ? 28.0 : (severity == 2) ? 14.0 : 5.0;
    } else if (severity == 3) {
        score -= 35.0;
    }

    /* Quality rating bonus (1 to 5 stars) */
    score += h->rating * 2.5;

    return score;
}

/* Sorts hospitals in descending order of priority_score (easy to trace) */
static void sort_hospitals(Hospital h[MAX_HOSPITALS]) {
    for (int i = 0; i < MAX_HOSPITALS - 1; i++) {
        for (int j = 0; j < MAX_HOSPITALS - 1 - i; j++) {
            if (h[j].priority_score < h[j + 1].priority_score) {
                Hospital temp = h[j];
                h[j] = h[j + 1];
                h[j + 1] = temp;
            }
        }
    }
}

/* Checks whether edge (a, b) is part of the top-ranked hospital's route */
static int is_edge_in_top_path(int a, int b, const Hospital *top) {
    for (int i = 0; i < top->path_len - 1; i++) {
        int u = top->path[i];
        int v = top->path[i + 1];
        if ((u == a && v == b) || (u == b && v == a)) {
            return 1;
        }
    }
    return 0;
}

/* Returns hospital index if `node_id` hosts one, otherwise -1 */
static int hospital_at_node(int node_id, const Hospital h[MAX_HOSPITALS]) {
    for (int i = 0; i < MAX_HOSPITALS; i++) {
        if (h[i].node_id == node_id) return i;
    }
    return -1;
}

/* Parses query parameters from "GET /?start=0&severity=3&scenario=0 HTTP/1.1" */
static void parse_query(const char *req, int *start_node, int *severity, int *scenario) {
    const char *q = strstr(req, "GET /?");
    if (!q) return;

    const char *p_start = strstr(q, "start=");
    if (p_start) {
        int val = atoi(p_start + 6);
        if (val >= 0 && val < MAX_NODES) *start_node = val;
    }

    const char *p_sev = strstr(q, "severity=");
    if (p_sev) {
        int val = atoi(p_sev + 9);
        if (val >= 1 && val <= 3) *severity = val;
    }

    const char *p_scn = strstr(q, "scenario=");
    if (p_scn) {
        int val = atoi(p_scn + 9);
        if (val >= 0 && val <= 2) *scenario = val;
    }
}

/* Builds the full HTML page dynamically into `html_buf` */
static void build_html_page(char *html_buf, size_t buf_size, int start_node, int severity, int scenario, Hospital h[MAX_HOSPITALS]) {
    size_t pos = 0;

    pos += snprintf(html_buf + pos, buf_size - pos,
        "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"UTF-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1.0\">"
        "<title>Nearby Hospital Prioritization &amp; Route Mapper (C)</title>"
        "<style>"
        "body{font-family:system-ui,-apple-system,sans-serif;background:#f4f6f9;color:#1e293b;margin:0;padding:24px;}"
        ".wrap{max-width:1100px;margin:0 auto;}"
        "h1{margin:0 0 6px;font-size:24px;color:#0f172a;}"
        ".sub{color:#475569;margin:0 0 20px;font-size:14px;}"
        ".badge{display:inline-block;background:#dbeafe;color:#1d4ed8;font-weight:600;padding:3px 9px;border-radius:999px;font-size:12px;margin-left:8px;}"
        ".controls{background:#fff;padding:16px;border-radius:12px;box-shadow:0 1px 3px rgba(0,0,0,.08);display:flex;flex-wrap:wrap;gap:14px;align-items:end;margin-bottom:20px;}"
        ".field{display:flex;flex-direction:column;gap:5px;}"
        "label{font-size:12px;font-weight:700;text-transform:uppercase;color:#475569;}"
        "select,button{padding:9px 12px;border-radius:8px;border:1px solid #cbd5e1;font-size:14px;background:#fff;}"
        "button{background:#0f172a;color:#fff;border:none;font-weight:600;cursor:pointer;}"
        "button:hover{background:#1e293b;}"
        ".grid{display:grid;grid-template-columns:1.35fr 1fr;gap:20px;margin-bottom:20px;}"
        "@media(max-width:860px){.grid{grid-template-columns:1fr;}}"
        ".card{background:#fff;border-radius:12px;padding:18px;box-shadow:0 1px 3px rgba(0,0,0,.08);}"
        ".card h2{margin:0 0 12px;font-size:17px;}"
        ".top-box{background:#ecfdf5;border:1px solid #6ee7b7;border-radius:10px;padding:14px;margin-bottom:14px;}"
        ".top-name{font-size:19px;font-weight:700;color:#065f46;margin:4px 0;}"
        ".meta{font-size:13px;color:#064e3b;}"
        "table{width:100%%;border-collapse:collapse;font-size:13px;}"
        "th,td{padding:10px 8px;text-align:left;border-bottom:1px solid #e2e8f0;}"
        "th{background:#f8fafc;color:#475569;font-size:11px;text-transform:uppercase;}"
        "tr.rank1{background:#f0fdf4;font-weight:600;}"
        ".tag-ok{background:#dcfce7;color:#166534;padding:2px 7px;border-radius:6px;font-size:11px;font-weight:600;}"
        ".tag-no{background:#fee2e2;color:#991b1b;padding:2px 7px;border-radius:6px;font-size:11px;font-weight:600;}"
        "ol{margin:8px 0 0 18px;padding:0;font-size:13.5px;line-height:1.55;color:#334155;}"
        "li{margin-bottom:6px;}"
        "</style></head><body><div class=\"wrap\">"
        "<h1>Nearby Hospital Prioritization &amp; Route Mapper <span class=\"badge\">Pure C Server</span></h1>"
        "<p class=\"sub\">Shortest paths via Dijkstra's algorithm &amp; triage ranking served directly from <code>hospital_mapper.c</code></p>"
    );

    /* Controls Form */
    pos += snprintf(html_buf + pos, buf_size - pos,
        "<form class=\"controls\" method=\"GET\" action=\"/\">"
        "<div class=\"field\"><label for=\"start\">Ambulance Start Node</label><select id=\"start\" name=\"start\">"
    );
    for (int i = 0; i < MAX_NODES; i++) {
        pos += snprintf(html_buf + pos, buf_size - pos,
            "<option value=\"%d\"%s>%d: %s</option>",
            city_nodes[i].id, (i == start_node) ? " selected" : "",
            city_nodes[i].id, city_nodes[i].name
        );
    }
    pos += snprintf(html_buf + pos, buf_size - pos,
        "</select></div>"
        "<div class=\"field\"><label for=\"severity\">Triage Severity</label><select id=\"severity\" name=\"severity\">"
        "<option value=\"1\"%s>1 - Low</option>"
        "<option value=\"2\"%s>2 - Medium</option>"
        "<option value=\"3\"%s>3 - Critical</option>"
        "</select></div>"
        "<div class=\"field\"><label for=\"scenario\">Capacity Scenario</label><select id=\"scenario\" name=\"scenario\">"
        "<option value=\"0\"%s>Normal Capacity</option>"
        "<option value=\"1\"%s>ER Surge (0 Beds at Clinics)</option>"
        "<option value=\"2\"%s>ICU Shortage</option>"
        "</select></div>"
        "<div class=\"field\"><button type=\"submit\">Calculate Route &amp; Rank</button></div>"
        "</form>",
        (severity == 1) ? " selected" : "",
        (severity == 2) ? " selected" : "",
        (severity == 3) ? " selected" : "",
        (scenario == 0) ? " selected" : "",
        (scenario == 1) ? " selected" : "",
        (scenario == 2) ? " selected" : ""
    );

    /* Grid: SVG Map + Top Recommendation */
    pos += snprintf(html_buf + pos, buf_size - pos,
        "<div class=\"grid\"><div class=\"card\"><h2>City Road Graph &amp; Recommended Route</h2>"
        "<svg viewBox=\"0 0 680 460\" width=\"100%%\" style=\"background:#f8fafc;border:1px solid #e2e8f0;border-radius:8px;\">"
    );

    /* Draw undirected roads (upper triangle only) */
    for (int i = 0; i < MAX_NODES; i++) {
        for (int j = i + 1; j < MAX_NODES; j++) {
            int w = road_graph[i][j];
            if (w > 0) {
                int active = is_edge_in_top_path(i, j, &h[0]);
                int mx = (city_nodes[i].x + city_nodes[j].x) / 2;
                int my = (city_nodes[i].y + city_nodes[j].y) / 2;

                pos += snprintf(html_buf + pos, buf_size - pos,
                    "<line x1=\"%d\" y1=\"%d\" x2=\"%d\" y2=\"%d\" stroke=\"%s\" stroke-width=\"%d\"/>"
                    "<rect x=\"%d\" y=\"%d\" width=\"24\" height=\"15\" rx=\"4\" fill=\"#ffffff\" stroke=\"#cbd5e1\"/>"
                    "<text x=\"%d\" y=\"%d\" font-size=\"10\" font-weight=\"700\" fill=\"#334155\" text-anchor=\"middle\">%d km</text>",
                    city_nodes[i].x, city_nodes[i].y,
                    city_nodes[j].x, city_nodes[j].y,
                    active ? "#16a34a" : "#cbd5e1",
                    active ? 5 : 2,
                    mx - 12, my - 8,
                    mx, my + 3, w
                );
            }
        }
    }

    /* Draw nodes */
    for (int i = 0; i < MAX_NODES; i++) {
        int h_idx = hospital_at_node(i, h);
        int is_start = (i == start_node);
        int is_top_dest = (i == h[0].node_id);

        const char *fill = "#3b82f6";
        if (is_start) fill = "#0f172a";
        else if (is_top_dest) fill = "#16a34a";
        else if (h_idx != -1) fill = "#dc2626";

        pos += snprintf(html_buf + pos, buf_size - pos,
            "<g><circle cx=\"%d\" cy=\"%d\" r=\"15\" fill=\"%s\" stroke=\"#ffffff\" stroke-width=\"2.5\"/>"
            "<text x=\"%d\" y=\"%d\" font-size=\"11\" font-weight=\"700\" fill=\"#ffffff\" text-anchor=\"middle\">%d</text>"
            "<text x=\"%d\" y=\"%d\" font-size=\"11\" font-weight=\"600\" fill=\"#1e293b\" text-anchor=\"middle\">%s%s</text></g>",
            city_nodes[i].x, city_nodes[i].y, fill,
            city_nodes[i].x, city_nodes[i].y + 4, i,
            city_nodes[i].x, city_nodes[i].y + 28,
            city_nodes[i].name,
            is_start ? " (Start)" : ""
        );
    }

    pos += snprintf(html_buf + pos, buf_size - pos, "</svg></div>");

    /* Right column: Top Hospital Summary + Teacher Walkthrough */
    pos += snprintf(html_buf + pos, buf_size - pos,
        "<div class=\"card\"><h2>Recommended Hospital (#1)</h2>"
        "<div class=\"top-box\"><div style=\"font-size:11px;font-weight:700;color:#047857;text-transform:uppercase;\">Highest Priority Match</div>"
        "<div class=\"top-name\">%s</div>"
        "<div class=\"meta\">Shortest Distance: <strong>%d km</strong> &bull; Open Beds: <strong>%d</strong> &bull; ICU: <strong>%s</strong> &bull; Score: <strong>%.1f</strong></div>"
        "<div class=\"meta\" style=\"margin-top:6px;\">Route: <strong>",
        h[0].name, h[0].distance_km, h[0].available_beds,
        h[0].has_icu ? "Available" : "None", h[0].priority_score
    );

    for (int i = 0; i < h[0].path_len; i++) {
        pos += snprintf(html_buf + pos, buf_size - pos, "%s%d (%s)",
            (i > 0) ? " &rarr; " : "",
            h[0].path[i], city_nodes[h[0].path[i]].name
        );
    }

    pos += snprintf(html_buf + pos, buf_size - pos,
        "</strong></div></div>"
        "<h2>Teacher Walkthrough</h2>"
        "<ol>"
        "<li><strong>C Web Server:</strong> A TCP socket listens on port <code>8080</code>, parses the URL query string (<code>start</code>, <code>severity</code>, <code>scenario</code>), and returns HTML.</li>"
        "<li><strong>Graph &amp; Dijkstra:</strong> The 9&times;9 matrix <code>road_graph</code> stores road distances; <code>dijkstra_path()</code> finds the minimum-distance route to each hospital.</li>"
        "<li><strong>Priority Scoring:</strong> <code>compute_priority()</code> penalizes longer distance and zero beds, while rewarding ICU capability when severity is Critical.</li>"
        "</ol></div></div>"
    );

    /* Ranked Hospitals Table */
    pos += snprintf(html_buf + pos, buf_size - pos,
        "<div class=\"card\"><h2>Hospital Priority Ranking</h2>"
        "<table><thead><tr>"
        "<th>Rank</th><th>Hospital</th><th>Node</th><th>Distance</th>"
        "<th>Route Path</th><th>Beds</th><th>ICU</th><th>Rating</th><th>Score</th>"
        "</tr></thead><tbody>"
    );

    for (int i = 0; i < MAX_HOSPITALS; i++) {
        pos += snprintf(html_buf + pos, buf_size - pos,
            "<tr class=\"%s\"><td>#%d</td><td>%s</td><td>%d (%s)</td><td>%d km</td><td>",
            (i == 0) ? "rank1" : "", i + 1, h[i].name,
            h[i].node_id, city_nodes[h[i].node_id].name, h[i].distance_km
        );

        for (int k = 0; k < h[i].path_len; k++) {
            pos += snprintf(html_buf + pos, buf_size - pos, "%s%d", (k > 0) ? " &rarr; " : "", h[i].path[k]);
        }

        pos += snprintf(html_buf + pos, buf_size - pos,
            "</td><td>%d</td><td><span class=\"%s\">%s</span></td><td>%d/5</td><td>%.1f</td></tr>",
            h[i].available_beds,
            h[i].has_icu ? "tag-ok" : "tag-no",
            h[i].has_icu ? "Yes" : "No",
            h[i].rating,
            h[i].priority_score
        );
    }

    pos += snprintf(html_buf + pos, buf_size - pos,
        "</tbody></table></div></div></body></html>"
    );
}

int main(void) {
#ifdef _WIN32
    WSADATA wsa_data;
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        printf("WSAStartup failed.\n");
        return 1;
    }
#endif

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("Socket creation failed");
        return 1;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("Bind failed");
        CLOSE_SOCKET(server_fd);
        return 1;
    }

    if (listen(server_fd, 10) < 0) {
        perror("Listen failed");
        CLOSE_SOCKET(server_fd);
        return 1;
    }

    printf("Hospital Prioritization & Route Mapper running at http://localhost:%d\n", PORT);
    printf("Press Ctrl+C to stop the server.\n");

    char *recv_buf = (char *)malloc(4096);
    char *html_buf = (char *)malloc(BUFFER_SIZE);
    char *http_resp = (char *)malloc(BUFFER_SIZE + 512);

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) continue;

        memset(recv_buf, 0, 4096);
        int bytes_read = recv(client_fd, recv_buf, 4095, 0);
        if (bytes_read > 0) {
            int start_node = 0;
            int severity = 3;
            int scenario = 0;

            parse_query(recv_buf, &start_node, &severity, &scenario);

            Hospital hospitals[MAX_HOSPITALS];
            init_hospitals(hospitals, scenario);

            for (int i = 0; i < MAX_HOSPITALS; i++) {
                hospitals[i].distance_km = dijkstra_path(
                    start_node,
                    hospitals[i].node_id,
                    hospitals[i].path,
                    &hospitals[i].path_len
                );
                hospitals[i].priority_score = compute_priority(&hospitals[i], severity);
            }

            sort_hospitals(hospitals);
            build_html_page(html_buf, BUFFER_SIZE, start_node, severity, scenario, hospitals);

            int body_len = (int)strlen(html_buf);
            int resp_len = snprintf(
                http_resp, BUFFER_SIZE + 512,
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/html; charset=UTF-8\r\n"
                "Content-Length: %d\r\n"
                "Connection: close\r\n\r\n%s",
                body_len, html_buf
            );

            send(client_fd, http_resp, resp_len, 0);
        }

        CLOSE_SOCKET(client_fd);
    }

    free(recv_buf);
    free(html_buf);
    free(http_resp);
    CLOSE_SOCKET(server_fd);

#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}