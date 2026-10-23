document.querySelectorAll("#addEntryWindow table").forEach((table) => {
    const tbody = table.querySelector("tbody");
    const addButton = table.nextElementSibling.querySelector("button");

    addButton.addEventListener("click", () => {
        const newRow = tbody.rows[0].cloneNode(true);

        newRow.querySelectorAll("input, select").forEach((field) => {
            if (field.tagName === "SELECT") {
                field.selectedIndex = 0;
            } else {
                field.value = "";
            }
        });

        tbody.appendChild(newRow);
    });

    tbody.addEventListener("click", (event) => {
        if (event.target.closest("button.removeTableRow")) {
            const row = event.target.closest("tr");

            if (tbody.rows.length > 1) {
                row.remove();
            } else {
                row.querySelectorAll("input, select, textarea").forEach((field) => {
                    if (field.tagName === "SELECT") {
                        field.selectedIndex = 0;
                    } else {
                        field.value = "";
                    }
                });
            }
        }
    });
});

const windows = document.querySelectorAll(".window");
const navigationButtons = document.querySelectorAll("[data-window-target]");

navigationButtons.forEach((button) => {
    button.addEventListener("click", () => {
        const targetID = button.dataset.windowTarget;

        windows.forEach((windowElement) => {
            windowElement.classList.toggle("is-active", windowElement.id === targetID);
        });

        navigationButtons.forEach((navigationButton) => {
            navigationButton.setAttribute("aria-pressed", String(navigationButton === button));
        });
    });
});
