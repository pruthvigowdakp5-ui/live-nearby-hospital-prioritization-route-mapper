/*
 * Nearby Hospital Prioritization & Route Mapper
 * Standard C (C99/C11) - Compiles cleanly with: gcc -Wall -Wextra -lm hospital_router.c -o hospital_router
 *
 * This program helps a user:
 *   1. Select their current intersection/location and emergency severity.
 *   2. Score and rank nearby hospitals based on distance, bed availability, and trauma capability.
 *   3. Find and display the shortest road route using Dijkstra's algorithm.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_HOSPITALS 6
#define MAX_NODES 8
#define INF 999999.0

/* Structure to represent a nearby hospital */
typedef struct {
    int id;
    char name[50];
    int nodeIndex;          /* Intersection node where this hospital is located */
    int bedsAvailable;      /* Number of open emergency beds */
    int traumaRating;       /* Trauma/ICU capability rating from 1 (basic) to 5 (Level-1 Trauma) */
    double baseWaitMin;     /* Average triage/check-in wait time in minutes */
} Hospital;

/* Structure to store the calculated priority score and breakdown for a hospital */
typedef struct {
    int hospitalIndex;
    double distanceKm;
    double travelTimeMin;
    double distanceScore;
    double bedScore;
    double capabilityScore;
    double totalScore;
} HospitalScore;

/* Names of the 8 intersections/locations in our city road network */
const char *NODE_NAMES[MAX_NODES] = {
    "Downtown Square",      /* 0 */
    "Northgate Junction",   /* 1 */
    "Eastside Market",      /* 2 */
    "Central Station",      /* 3 */
    "Westbrook Park",       /* 4 */
    "Southbridge Cross",    /* 5 */
    "Riverfront Ave",       /* 6 */
    "Hilltop Circle"        /* 7 */
};

/*
 * Adjacency matrix representing road distances (in km) between intersections.
 * 0.0 means no direct road between those two nodes.
 */
double roadGraph[MAX_NODES][MAX_NODES] = {
    /* 0     1     2     3     4     5     6     7  */
    { 0.0,  3.5,  0.0,  2.0,  4.0,  0.0,  0.0,  0.0 }, /* 0: Downtown Square */
    { 3.5,  0.0,  3.0,  2.5,  0.0,  0.0,  0.0,  5.0 }, /* 1: Northgate Junction */
    { 0.0,  3.0,  0.0,  3.2,  0.0,  4.5,  2.8,  0.0 }, /* 2: Eastside Market */
    { 2.0,  2.5,  3.2,  0.0,  2.2,  3.0,  0.0,  0.0 }, /* 3: Central Station */
    { 4.0,  0.0,  0.0,  2.2,  0.0,  2.5,  0.0,  3.8 }, /* 4: Westbrook Park */
    { 0.0,  0.0,  4.5,  3.0,  2.5,  0.0,  2.0,  4.2 }, /* 5: Southbridge Cross */
    { 0.0,  0.0,  2.8,  0.0,  0.0,  2.0,  0.0,  3.5 }, /* 6: Riverfront Ave */
    { 0.0,  5.0,  0.0,  0.0,  3.8,  4.2,  3.5,  0.0 }  /* 7: Hilltop Circle */
};

/* Sample dataset of 6 nearby hospitals */
Hospital hospitals[MAX_HOSPITALS] = {
    { 1, "City General Hospital",     1, 12, 5, 10.0 },
    { 2, "Eastside Urgent Care",      2,  8, 2,  5.0 },
    { 3, "Westbrook Medical Center",  4,  5, 4,  8.0 },
    { 4, "Southbridge Trauma Clinic", 5,  3, 5, 12.0 },
    { 5, "Riverfront Community Hosp", 6, 15, 3,  7.0 },
    { 6, "Hilltop Memorial",          7,  0, 4, 15.0 }
};

/*
 * Clears any leftover characters in the input buffer.
 * Why: Prevents invalid text input from causing infinite loops in scanf.
 */
void clearInputBuffer(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF) {
        /* discard */
    }
}

/*
 * Safely reads an integer between minVal and maxVal from the user.
 * Keeps prompting until a valid number in range is entered.
 */
int getValidInt(const char *prompt, int minVal, int maxVal) {
    int value;
    while (1) {
        printf("%s", prompt);
        if (scanf("%d", &value) == 1) {
            clearInputBuffer();
            if (value >= minVal && value <= maxVal) {
                return value;
            }
            printf("Please enter a number between %d and %d.\n", minVal, maxVal);
        } else {
            clearInputBuffer();
            printf("Invalid input. Please enter a whole number.\n");
        }
    }
}

/*
 * Dijkstra's Shortest-Path Algorithm
 * Computes the shortest road distance from startNode to every other node.
 * Also fills parent[] so we can reconstruct the exact route later.
 */
void dijkstra(int startNode, double dist[MAX_NODES], int parent[MAX_NODES]) {
    int visited[MAX_NODES];

    for (int i = 0; i < MAX_NODES; i++) {
        dist[i] = INF;
        visited[i] = 0;
        parent[i] = -1;
    }
    dist[startNode] = 0.0;

    for (int count = 0; count < MAX_NODES - 1; count++) {
        /* Pick the unvisited node with the smallest known distance */
        double minDist = INF;
        int u = -1;
        for (int i = 0; i < MAX_NODES; i++) {
            if (!visited[i] && dist[i] < minDist) {
                minDist = dist[i];
                u = i;
            }
        }

        if (u == -1) {
            break; /* Remaining nodes are unreachable */
        }

        visited[u] = 1;

        /* Update distances to neighbors of u */
        for (int v = 0; v < MAX_NODES; v++) {
            if (!visited[v] && roadGraph[u][v] > 0.0) {
                double newDist = dist[u] + roadGraph[u][v];
                if (newDist < dist[v]) {
                    dist[v] = newDist;
                    parent[v] = u;
                }
            }
        }
    }
}

/*
 * Calculates the Priority Score for a single hospital.
 *
 * Formula (out of ~100 points):
 *   1. Distance Score (max 40 pts): 40.0 - (distanceKm * 3.0), minimum 0
 *   2. Bed Score (max 25 pts):      bedsAvailable * 2.5, capped at 25.0 (0 if no beds)
 *   3. Capability Score (max 35 pts):
 *        - Severity 1 (Minor):    15.0 + (traumaRating * 4.0)
 *        - Severity 2 (Moderate): traumaRating * 6.0 (penalty -10 if rating < 3)
 *        - Severity 3 (Critical): traumaRating * 7.0 (penalty -15 if rating < 4)
 */
HospitalScore evaluateHospital(int hospIdx, double distanceKm, int severity) {
    HospitalScore hs;
    Hospital h = hospitals[hospIdx];

    hs.hospitalIndex = hospIdx;
    hs.distanceKm = distanceKm;
    /* Assume average city emergency speed of 40 km/h (0.67 km/min) + base wait */
    hs.travelTimeMin = (distanceKm / 40.0) * 60.0 + h.baseWaitMin;

    /* 1. Distance Score */
    hs.distanceScore = 40.0 - (distanceKm * 3.0);
    if (hs.distanceScore < 0.0) {
        hs.distanceScore = 0.0;
    }

    /* 2. Bed Availability Score */
    if (h.bedsAvailable <= 0) {
        hs.bedScore = 0.0;
    } else {
        hs.bedScore = h.bedsAvailable * 2.5;
        if (hs.bedScore > 25.0) {
            hs.bedScore = 25.0;
        }
    }

    /* 3. Capability Match Score */
    if (severity == 1) {
        hs.capabilityScore = 15.0 + (h.traumaRating * 4.0);
    } else if (severity == 2) {
        hs.capabilityScore = h.traumaRating * 6.0;
        if (h.traumaRating < 3) {
            hs.capabilityScore -= 10.0;
        }
    } else {
        hs.capabilityScore = h.traumaRating * 7.0;
        if (h.traumaRating < 4) {
            hs.capabilityScore -= 15.0;
        }
    }

    if (hs.capabilityScore < 0.0) {
        hs.capabilityScore = 0.0;
    }

    hs.totalScore = hs.distanceScore + hs.bedScore + hs.capabilityScore;
    return hs;
}

/*
 * Computes scores for all hospitals and sorts them from highest to lowest totalScore.
 * Uses simple bubble sort for readability.
 */
void rankHospitals(int startNode, int severity, HospitalScore ranked[MAX_HOSPITALS]) {
    double dist[MAX_NODES];
    int parent[MAX_NODES];
    dijkstra(startNode, dist, parent);

    for (int i = 0; i < MAX_HOSPITALS; i++) {
        int targetNode = hospitals[i].nodeIndex;
        ranked[i] = evaluateHospital(i, dist[targetNode], severity);
    }

    /* Sort descending by totalScore */
    for (int i = 0; i < MAX_HOSPITALS - 1; i++) {
        for (int j = 0; j < MAX_HOSPITALS - i - 1; j++) {
            if (ranked[j].totalScore < ranked[j + 1].totalScore) {
                HospitalScore temp = ranked[j];
                ranked[j] = ranked[j + 1];
                ranked[j + 1] = temp;
            }
        }
    }
}

/*
 * Prints the ranked hospital table along with the score breakdown.
 */
void displayRankedHospitals(int startNode, int severity, HospitalScore ranked[MAX_HOSPITALS]) {
    const char *sevText = (severity == 1) ? "Minor" : (severity == 2 ? "Moderate" : "Critical/Trauma");

    printf("\n================================================================================\n");
    printf("  HOSPITAL PRIORITY RANKING\n");
    printf("  Start: %s (Node %d) | Severity: %d (%s)\n",
           NODE_NAMES[startNode], startNode, severity, sevText);
    printf("================================================================================\n");
    printf("Formula: Total = Distance(max 40) + Beds(max 25) + Capability(max 35)\n\n");

    printf("%-4s %-26s %-6s %-5s %-5s %-18s %-7s\n",
           "Rank", "Hospital Name", "Dist", "Beds", "Trau", "Breakdown(D/B/C)", "TOTAL");
    printf("--------------------------------------------------------------------------------\n");

    for (int i = 0; i < MAX_HOSPITALS; i++) {
        HospitalScore hs = ranked[i];
        Hospital h = hospitals[hs.hospitalIndex];
        printf("#%-3d %-26s %4.1fkm %-5d %d/5   %4.1f / %4.1f / %4.1f  %6.1f\n",
               i + 1,
               h.name,
               hs.distanceKm,
               h.bedsAvailable,
               h.traumaRating,
               hs.distanceScore,
               hs.bedScore,
               hs.capabilityScore,
               hs.totalScore);
    }
    printf("================================================================================\n");
}

/*
 * Prints the step-by-step shortest route from startNode to a chosen hospital.
 */
void printRouteToHospital(int startNode, int hospIdx) {
    double dist[MAX_NODES];
    int parent[MAX_NODES];
    dijkstra(startNode, dist, parent);

    Hospital h = hospitals[hospIdx];
    int targetNode = h.nodeIndex;

    printf("\n--------------------------------------------------------------------------------\n");
    printf("  ROUTE MAPPER -> %s (at %s)\n", h.name, NODE_NAMES[targetNode]);
    printf("--------------------------------------------------------------------------------\n");

    if (dist[targetNode] >= INF) {
        printf("No road path found from %s to %s.\n", NODE_NAMES[startNode], NODE_NAMES[targetNode]);
        return;
    }

    /* Reconstruct path backwards from targetNode to startNode */
    int path[MAX_NODES];
    int pathLen = 0;
    int curr = targetNode;
    while (curr != -1) {
        path[pathLen++] = curr;
        curr = parent[curr];
    }

    printf("Shortest Path: ");
    for (int i = pathLen - 1; i >= 0; i--) {
        printf("%s", NODE_NAMES[path[i]]);
        if (i > 0) {
            printf(" -> ");
        }
    }
    printf("\n");

    double estDriveMin = (dist[targetNode] / 40.0) * 60.0;
    printf("Total Road Distance : %.1f km\n", dist[targetNode]);
    printf("Est. Drive Time     : %.1f min (at 40 km/h avg)\n", estDriveMin);
    printf("Est. Total (+Wait)  : %.1f min\n", estDriveMin + h.baseWaitMin);
    printf("--------------------------------------------------------------------------------\n");
}

/*
 * Displays all intersections and direct road connections.
 */
void displayRoadNetwork(void) {
    printf("\n================ CITY ROAD NETWORK ================\n");
    for (int i = 0; i < MAX_NODES; i++) {
        printf("[%d] %-20s -> ", i, NODE_NAMES[i]);
        int first = 1;
        for (int j = 0; j < MAX_NODES; j++) {
            if (roadGraph[i][j] > 0.0) {
                if (!first) printf(", ");
                printf("%d (%.1fkm)", j, roadGraph[i][j]);
                first = 0;
            }
        }
        printf("\n");
    }
    printf("===================================================\n");
}

/*
 * Prompts the user to pick their current intersection node and emergency severity.
 */
void configureUserStatus(int *startNode, int *severity) {
    printf("\n--- Select Your Current Location ---\n");
    for (int i = 0; i < MAX_NODES; i++) {
        printf("  [%d] %s\n", i, NODE_NAMES[i]);
    }
    *startNode = getValidInt("Enter location node (0-7): ", 0, MAX_NODES - 1);

    printf("\n--- Select Emergency Severity ---\n");
    printf("  [1] Minor (sprains, minor cuts, fever)\n");
    printf("  [2] Moderate (fractures, chest pain, high fever)\n");
    printf("  [3] Critical / Trauma (severe injury, stroke, cardiac arrest)\n");
    *severity = getValidInt("Enter severity level (1-3): ", 1, 3);
}

int main(void) {
    int startNode = 0; /* Default: Downtown Square */
    int severity = 2;  /* Default: Moderate */
    HospitalScore ranked[MAX_HOSPITALS];

    printf("===================================================\n");
    printf("   NEARBY HOSPITAL PRIORITIZATION & ROUTE MAPPER   \n");
    printf("===================================================\n");

    /* Initial setup */
    configureUserStatus(&startNode, &severity);
    rankHospitals(startNode, severity, ranked);

    int choice;
    do {
        printf("\n--- MAIN MENU (Location: %s | Severity: %d) ---\n",
               NODE_NAMES[startNode], severity);
        printf("  1. Change Location & Emergency Severity\n");
        printf("  2. View Ranked Hospitals & Priority Breakdown\n");
        printf("  3. Map Route to Top-Ranked Hospital\n");
        printf("  4. Map Route to a Specific Hospital\n");
        printf("  5. View City Road Network\n");
        printf("  0. Exit\n");

        choice = getValidInt("Choose an option (0-5): ", 0, 5);

        switch (choice) {
            case 1:
                configureUserStatus(&startNode, &severity);
                rankHospitals(startNode, severity, ranked);
                printf("Updated! Top-ranked hospital is now: %s\n",
                       hospitals[ranked[0].hospitalIndex].name);
                break;
            case 2:
                rankHospitals(startNode, severity, ranked);
                displayRankedHospitals(startNode, severity, ranked);
                break;
            case 3:
                rankHospitals(startNode, severity, ranked);
                printRouteToHospital(startNode, ranked[0].hospitalIndex);
                break;
            case 4:
                printf("\nSelect a hospital:\n");
                for (int i = 0; i < MAX_HOSPITALS; i++) {
                    printf("  [%d] %s (at %s)\n",
                           i + 1, hospitals[i].name, NODE_NAMES[hospitals[i].nodeIndex]);
                }
                {
                    int hChoice = getValidInt("Enter hospital number (1-6): ", 1, MAX_HOSPITALS);
                    printRouteToHospital(startNode, hChoice - 1);
                }
                break;
            case 5:
                displayRoadNetwork();
                break;
            case 0:
                printf("Exiting Hospital Route Mapper. Stay safe!\n");
                break;
        }
    } while (choice != 0);

    return 0;
}
