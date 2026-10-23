(function () {
	const API_BASE_URL = "http://127.0.0.1:8080/api";

	async function request(path, options = {}) {
		const response = await fetch(`${API_BASE_URL}${path}`, options);
		let envelope;

		try {
			envelope = await response.json();
		} catch {
			throw new Error(`The server returned an invalid response (HTTP ${response.status}).`);
		}

		if (!response.ok || envelope.error) {
			const message = envelope.error?.message || `Request failed with HTTP ${response.status}.`;
			const error = new Error(message);
			error.code = envelope.error?.code;
			error.status = response.status;
			throw error;
		}

		return envelope.data;
	}

	function post(path, body) {
		return request(path, {
			method: "POST",
			headers: { "Content-Type": "application/json" },
			body: JSON.stringify(body)
		});
	}

	const ServerReq = {
		health: () => request("/health"),
		getClients: (includeDeleted = false) => request(`/clients${includeDeleted ? "?includeDeleted=true" : ""}`),
		getProjects: (includeDeleted = false) => request(`/projects${includeDeleted ? "?includeDeleted=true" : ""}`),
		getEmployees: (includeDeleted = false) => request(`/employees${includeDeleted ? "?includeDeleted=true" : ""}`),
		getEquipment: (includeDeleted = false) => request(`/equipment${includeDeleted ? "?includeDeleted=true" : ""}`),
		getEntries: (page = 1) => request(`/entries?page=${encodeURIComponent(page)}`),
		deleteEntry: (entryID) => request(`/entries/${encodeURIComponent(entryID)}`, { method: "DELETE" }),
		createBackup: () => request("/backups", { method: "POST" }),
		deleteClient: (id) => request(`/clients/${encodeURIComponent(id)}`, { method: "DELETE" }),
		deleteProject: (id) => request(`/projects/${encodeURIComponent(id)}`, { method: "DELETE" }),
		deleteEmployee: (id) => request(`/employees/${encodeURIComponent(id)}`, { method: "DELETE" }),
		deleteEquipment: (id) => request(`/equipment/${encodeURIComponent(id)}`, { method: "DELETE" }),
		createClient: (clientName) => post("/clients", { clientName }),
		createProject: (clientID, projectName) => post("/projects", { clientID, projectName }),
		createEmployee: (fName, fCost) => post("/employees", { fName, fCost }),
		createEquipment: (eqName, eqCostParado, eqCostFuncionamento) =>
			post("/equipment", { eqName, eqCostParado, eqCostFuncionamento }),
		createEntry: (entry) => post("/entries", entry),
		getEntryActivities: (entryID) => request(`/entries/${encodeURIComponent(entryID)}/activities`),
		getEntryEmployees: (entryID) => request(`/entries/${encodeURIComponent(entryID)}/employees`),
		getEntryEquipment: (entryID) => request(`/entries/${encodeURIComponent(entryID)}/equipment`)
	};

	window.ServerReq = ServerReq;

	function getNonNegativeNumber(field, label) {
		const value = field.value.trim();
		const number = Number(value);

		if (!value || !Number.isFinite(number) || number < 0) {
			throw new Error(`${label} must be a finite, non-negative number.`);
		}

		return number;
	}

	function readRows(table, readRow) {
		return Array.from(table.querySelectorAll("tbody tr"))
			.map((row) => readRow(row))
			.filter((value) => value !== null);
	}

	function fillSelect(select, rows, idField, nameField) {
		select.replaceChildren(new Option("Select", ""));
		for (const item of rows) {
			select.add(new Option(item[nameField], String(item[idField])));
		}
	}

	function syncRowID(event) {
		if (event.target.tagName !== "SELECT") return;
		const row = event.target.closest("tr");
		const idField = row?.querySelector("input[readonly]");
		if (idField) idField.value = event.target.value;
	}

	async function loadCatalogs(windowElement, employeeNames, equipmentNames) {
		const [clients, projects, employees, equipment] = await Promise.all([
			ServerReq.getClients(),
			ServerReq.getProjects(),
			ServerReq.getEmployees(),
			ServerReq.getEquipment()
		]);
		const clientNames = new Map(clients.map((client) => [client.clientID, client.clientName]));
		employeeNames.clear();
		for (const employee of employees) employeeNames.set(employee.fID, employee.fName);
		equipmentNames.clear();
		for (const item of equipment) equipmentNames.set(item.eqID, item.eqName);
		const projectSelect = windowElement.querySelector("#obra");
		projectSelect.replaceChildren(new Option("Select", ""));
		for (const project of projects) {
			if (!clientNames.has(project.clientID)) continue;
			const option = new Option(project.projectName, String(project.projectID));
			option.dataset.clientName = clientNames.get(project.clientID) || "";
			projectSelect.add(option);
		}

		const tables = windowElement.querySelectorAll("table");
		for (const select of tables[1].querySelectorAll("tbody select")) {
			fillSelect(select, employees, "fID", "fName");
		}
		for (const select of tables[2].querySelectorAll("tbody select")) {
			fillSelect(select, equipment, "eqID", "eqName");
		}

		projectSelect.addEventListener("change", () => {
			windowElement.querySelector("#cliente").value =
				projectSelect.selectedOptions[0]?.dataset.clientName || "";
		});
		tables[1].addEventListener("change", syncRowID);
		tables[2].addEventListener("change", syncRowID);
	}

	function resetEntryForm(windowElement) {
		for (const table of windowElement.querySelectorAll("table")) {
			const tbody = table.querySelector("tbody");
			while (tbody.rows.length > 1) tbody.deleteRow(-1);
			const row = tbody.rows[0];
			row.querySelectorAll("input").forEach((field) => { field.value = ""; });
			row.querySelectorAll("select").forEach((field) => { field.selectedIndex = 0; });
		}
		windowElement.querySelector("#obra").selectedIndex = 0;
		windowElement.querySelector("#cliente").value = "";
		windowElement.querySelector("#data").value = "";
		windowElement.querySelector("textarea").value = "";
	}

	function readEntryForm(windowElement) {
		const projectSelect = windowElement.querySelector("#obra");
		const projectID = Number(projectSelect.value);
		if (!Number.isInteger(projectID) || projectID <= 0) {
			throw new Error("Select a valid obra before saving.");
		}

		const entryDate = windowElement.querySelector("#data").value;
		if (!/^\d{4}-\d{2}-\d{2}$/.test(entryDate)) {
			throw new Error("Select a valid entry date before saving.");
		}

		const tables = windowElement.querySelectorAll("table");
		const activities = readRows(tables[0], (row) => {
			const [descriptionField, quantityField] = row.querySelectorAll("input");
			const description = descriptionField.value.trim();
			const costText = quantityField.value.trim();

			if (!description && !costText) return null;
			if (!description) throw new Error("Enter a description for each activity.");

			return {
				entryActivDesc: description,
				entryActivCost: getNonNegativeNumber(quantityField, "Activity cost")
			};
		});

		const employees = readRows(tables[1], (row) => {
			const [idField, employeeSelect, durationField] = row.querySelectorAll("input, select");
			const selectedValue = employeeSelect.value;
			const durationText = durationField.value.trim();

			if (!selectedValue || selectedValue === "Select") {
				if (!durationText) return null;
				throw new Error("Select an employee for each duration.");
			}

			const fID = Number(selectedValue);
			if (!Number.isInteger(fID) || fID <= 0) {
				throw new Error("The selected employee does not have a valid ID.");
			}
			idField.value = String(fID);

			return {
				fID,
				entryFDuration: getNonNegativeNumber(durationField, "Employee duration")
			};
		});

		const equipment = readRows(tables[2], (row) => {
			const [idField, equipmentSelect, stoppedDurationField, workingDurationField] =
				row.querySelectorAll("input, select");
			const selectedValue = equipmentSelect.value;
			const stoppedDurationText = stoppedDurationField.value.trim();
			const workingDurationText = workingDurationField.value.trim();

			if (!selectedValue || selectedValue === "Select") {
				if (!stoppedDurationText && !workingDurationText) return null;
				throw new Error("Select equipment for each duration.");
			}

			const eqID = Number(selectedValue);
			if (!Number.isInteger(eqID) || eqID <= 0) {
				throw new Error("The selected equipment does not have a valid ID.");
			}
			idField.value = String(eqID);

			return {
				eqID,
				entryEqDurationParado: stoppedDurationText
					? getNonNegativeNumber(stoppedDurationField, "Stopped duration") : 0,
				entryEqDurationFuncionamento: workingDurationText
					? getNonNegativeNumber(workingDurationField, "Working duration") : 0
			};
		});

		const entryObs = windowElement.querySelector("textarea").value.trim();
		return {
			projectID,
			entryDate,
			entryObs: entryObs || null,
			activities,
			employees,
			equipment
		};
	}

	function initializeEntryForm() {
		const windowElement = document.querySelector("#addEntryWindow");
		const saveButton = windowElement?.querySelector("#addEntrySaveBtn");
		if (!windowElement || !saveButton) return;

		const entryListWindow = document.querySelector("#entryListWindow");
		const entryListRows = entryListWindow.querySelector("#entryListRows");
		const entryListStatus = entryListWindow.querySelector("#entryListStatus");
		const entryPageInfo = entryListWindow.querySelector("#entryPageInfo");
		const previousPageButton = entryListWindow.querySelector("#previousEntryPage");
		const nextPageButton = entryListWindow.querySelector("#nextEntryPage");
		const printDocument = document.querySelector("#entryPrintDocument");
		const backupButton = document.querySelector("#createBackupButton");
		const backupStatus = document.querySelector("#backupStatus");
		const employeeNames = new Map();
		const equipmentNames = new Map();
		const entrySummaries = new Map();
		const managementState = {
			projects: { page: 1, records: [] },
			clients: { page: 1, records: [] },
			employees: { page: 1, records: [] },
			equipment: { page: 1, records: [] }
		};
		let currentPage = 1;
		let totalPages = 0;
		let activeDataTab = "projects";

		const managementCatalogs = {
			projects: {
				load: async () => {
					const [projects, clients] = await Promise.all([
						ServerReq.getProjects(true), ServerReq.getClients(true)
					]);
					const clientNames = new Map(clients.map((client) => [client.clientID,
						`${client.clientName}${client.deleted ? " (eliminado)" : ""}`]));
					const clientSelect = document.querySelector("#newProjectClient");
					fillSelect(clientSelect, clients.filter((client) => !client.deleted),
						"clientID", "clientName");
					return projects.map((project) => ({
						id: project.projectID,
						values: [project.projectID, project.projectName,
							clientNames.get(project.clientID) || "Cliente eliminado",
							new Intl.NumberFormat("pt-PT", { minimumFractionDigits: 2,
								maximumFractionDigits: 2 }).format(project.totalCost)],
						deleted: project.deleted
					}));
				},
				create: () => ServerReq.createProject(
					Number(document.querySelector("#newProjectClient").value),
					document.querySelector("#addProjectForm [name=projectName]").value.trim()),
				remove: ServerReq.deleteProject
			},
			clients: {
				load: async () => (await ServerReq.getClients(true)).map((client) => ({
					id: client.clientID,
					values: [client.clientID, client.clientName],
					deleted: client.deleted
				})),
				create: () => ServerReq.createClient(
					document.querySelector("#addClientForm [name=clientName]").value.trim()),
				remove: ServerReq.deleteClient
			},
			employees: {
				load: async () => (await ServerReq.getEmployees(true)).map((employee) => ({
					id: employee.fID,
					values: [employee.fID, employee.fName,
						new Intl.NumberFormat("pt-PT", { minimumFractionDigits: 2,
							maximumFractionDigits: 2 }).format(employee.fCost)],
					deleted: employee.deleted
				})),
				create: () => ServerReq.createEmployee(
					document.querySelector("#addEmployeeForm [name=fName]").value.trim(),
					Number(document.querySelector("#addEmployeeForm [name=fCost]").value)),
				remove: ServerReq.deleteEmployee
			},
			equipment: {
			load: async () => (await ServerReq.getEquipment(true)).map((equipment) => ({
				id: equipment.eqID,
				values: [equipment.eqID, equipment.eqName,
					new Intl.NumberFormat("pt-PT", { minimumFractionDigits: 2,
						maximumFractionDigits: 2 }).format(equipment.eqCostParado),
					new Intl.NumberFormat("pt-PT", { minimumFractionDigits: 2,
						maximumFractionDigits: 2 }).format(equipment.eqCostFuncionamento)],
				deleted: equipment.deleted
			})),
			create: () => ServerReq.createEquipment(
				document.querySelector("#addEquipmentForm [name=eqName]").value.trim(),
				Number(document.querySelector("#addEquipmentForm [name=eqCostParado]").value),
				Number(document.querySelector("#addEquipmentForm [name=eqCostFuncionamento]").value)),
			remove: ServerReq.deleteEquipment
			}
		};

		function appendPrintTable(title, headings, rows) {
			const section = document.createElement("section");
			const heading = document.createElement("h2");
			heading.textContent = title;
			section.appendChild(heading);

			if (rows.length === 0) {
				const empty = document.createElement("p");
				empty.textContent = "Nenhum registo.";
				section.appendChild(empty);
				printDocument.appendChild(section);
				return;
			}

			const table = document.createElement("table");
			const headerRow = table.createTHead().insertRow();
			for (const label of headings) {
				const cell = document.createElement("th");
				cell.textContent = label;
				headerRow.appendChild(cell);
			}
			const body = table.createTBody();
			for (const values of rows) {
				const row = body.insertRow();
				for (const value of values) {
					const cell = row.insertCell();
					cell.textContent = String(value);
				}
			}
			section.appendChild(table);
			printDocument.appendChild(section);
		}

		async function printEntry(entry, button) {
			button.disabled = true;
			button.textContent = "A preparar...";
			try {
				const [activities, employees, equipment] = await Promise.all([
					ServerReq.getEntryActivities(entry.entryID),
					ServerReq.getEntryEmployees(entry.entryID),
					ServerReq.getEntryEquipment(entry.entryID)
				]);
				printDocument.replaceChildren();

				const title = document.createElement("h1");
				title.textContent = "PARTE DIÁRIA";
				printDocument.appendChild(title);
				const entryNumber = document.createElement("p");
				entryNumber.className = "printEntryNumber";
				entryNumber.textContent = `PD N.º ${entry.entryID}`;
				printDocument.appendChild(entryNumber);

				const summary = document.createElement("dl");
				for (const [label, value] of [
					["Data", entry.entryDate],
					["Obra", entry.projectName],
					["Cliente", entry.clientName]
				]) {
					const term = document.createElement("dt");
					term.textContent = label;
					const description = document.createElement("dd");
					description.textContent = value;
					summary.append(term, description);
				}
				printDocument.appendChild(summary);

				appendPrintTable("Atividades", ["Descrição"],
					activities.map((item) => [item.entryActivDesc]));
				appendPrintTable("Mão de obra", ["ID", "Nome", "Duração (h)"],
					employees.map((item) => [item.fID,
						employeeNames.get(item.fID) || `Funcionário ${item.fID}`,
						new Intl.NumberFormat("pt-PT", { maximumFractionDigits: 2 })
							.format(item.entryFDuration)]));
				appendPrintTable("Equipamento", ["ID", "Designação", "Duração parado (h)",
					"Duração em funcionamento (h)"],
					equipment.map((item) => [item.eqID,
						equipmentNames.get(item.eqID) || `Equipamento ${item.eqID}`,
						item.entryEqDurationParado, item.entryEqDurationFuncionamento]));
				if (entry.entryObs) {
					const observations = document.createElement("section");
					const heading = document.createElement("h2");
					heading.textContent = "Observações";
					const text = document.createElement("p");
					text.textContent = entry.entryObs;
					observations.append(heading, text);
					printDocument.appendChild(observations);
				}

				const previousTitle = document.title;
				document.title = "PARTE DIÁRIA";
				try {
					window.print();
				} finally {
					document.title = previousTitle;
				}
			} catch (error) {
				entryListStatus.textContent = `Não foi possível preparar a impressão: ${error.message}`;
			} finally {
				button.disabled = false;
				button.textContent = "Imprimir";
			}
		}

		async function loadEntryPage(page) {
			entryListStatus.textContent = "A carregar...";
			entryListRows.replaceChildren();
			entryPageInfo.textContent = "";
			previousPageButton.disabled = true;
			nextPageButton.disabled = true;

			try {
				const result = await ServerReq.getEntries(page);
				currentPage = result.page;
				totalPages = result.totalPages;
				entrySummaries.clear();
				for (const entry of result.items) {
					entrySummaries.set(entry.entryID, entry);
					const row = document.createElement("tr");
					const values = [
						entry.entryID,
						entry.entryDate,
						new Intl.NumberFormat("pt-PT", {
							minimumFractionDigits: 2,
							maximumFractionDigits: 2
						}).format(entry.employeeCost),
						new Intl.NumberFormat("pt-PT", { minimumFractionDigits: 2,
							maximumFractionDigits: 2 }).format(entry.activityCost),
						new Intl.NumberFormat("pt-PT", { minimumFractionDigits: 2,
							maximumFractionDigits: 2 }).format(entry.equipmentCost),
						entry.projectName,
						entry.clientName
					];
					for (const value of values) {
						const cell = document.createElement("td");
						cell.textContent = String(value);
						row.appendChild(cell);
					}
					const actionCell = document.createElement("td");
					const printButton = document.createElement("button");
					printButton.type = "button";
					printButton.textContent = "Imprimir";
					printButton.dataset.printEntry = String(entry.entryID);
					printButton.title = `Imprimir entrada ${entry.entryID}`;
					actionCell.appendChild(printButton);
					const deleteButton = document.createElement("button");
					deleteButton.type = "button";
					deleteButton.textContent = "Eliminar";
					deleteButton.dataset.deleteEntry = String(entry.entryID);
					actionCell.appendChild(deleteButton);
					row.appendChild(actionCell);
					entryListRows.appendChild(row);
				}
				entryListStatus.textContent = result.totalCount
					? `${result.totalCount} entrada(s).`
					: "Nenhuma entrada encontrada.";
				entryPageInfo.textContent = totalPages
					? `Página ${currentPage} de ${totalPages}`
					: "";
				previousPageButton.disabled = currentPage <= 1;
				nextPageButton.disabled = currentPage >= totalPages;
			} catch (error) {
				entryListStatus.textContent = `Não foi possível carregar entradas: ${error.message}`;
			}
		}

		async function loadManagementPage(kind, requestedPage = 1) {
			const state = managementState[kind];
			const status = document.querySelector(`[data-catalog-status="${kind}"]`);
			const rows = document.querySelector(`[data-catalog-rows="${kind}"]`);
			const pageInfo = document.querySelector(`[data-catalog-page-info="${kind}"]`);
			status.textContent = "A carregar...";
			rows.replaceChildren();

			try {
				state.records = await managementCatalogs[kind].load();
				const pageCount = Math.max(1, Math.ceil(state.records.length / 10));
				state.page = Math.min(Math.max(requestedPage, 1), pageCount);
				const pageRows = state.records.slice((state.page - 1) * 10, state.page * 10);
				for (const record of pageRows) {
					const row = document.createElement("tr");
					row.classList.toggle("is-deleted", record.deleted);
					for (const value of record.values) {
						const cell = document.createElement("td");
						cell.textContent = String(value);
						row.appendChild(cell);
					}
					const actionCell = document.createElement("td");
					const deleteButton = document.createElement("button");
					deleteButton.type = "button";
					deleteButton.textContent = record.deleted ? "Eliminado" : "Eliminar";
					deleteButton.disabled = record.deleted;
					if (!record.deleted) {
						deleteButton.dataset.deleteCatalog = kind;
						deleteButton.dataset.recordID = String(record.id);
						deleteButton.dataset.recordName = String(record.values[1]);
					}
					actionCell.appendChild(deleteButton);
					row.appendChild(actionCell);
					rows.appendChild(row);
				}
				if (pageRows.length === 0) {
					const row = document.createElement("tr");
					const cell = document.createElement("td");
					cell.colSpan = kind === "employees" || kind === "projects" ? 4 : 3;
					cell.textContent = "Nenhum registo encontrado.";
					row.appendChild(cell);
					rows.appendChild(row);
				}
				status.textContent = `${state.records.length} registo(s).`;
				pageInfo.textContent = `Página ${state.page} de ${pageCount}`;
				for (const button of document.querySelectorAll(`[data-catalog-page="${kind}"]`)) {
					const step = Number(button.dataset.pageStep);
					button.disabled = step < 0 ? state.page <= 1 : state.page >= pageCount;
				}
			} catch (error) {
				status.textContent = `Não foi possível carregar os registos: ${error.message}`;
			}
		}

		async function refreshEntryCatalogs() {
			try {
				await loadCatalogs(windowElement, employeeNames, equipmentNames);
			} catch (error) {
				entryListStatus.textContent = `Não foi possível atualizar os seletores: ${error.message}`;
			}
		}

		const managementForms = {
			projects: document.querySelector("#addProjectForm"),
			clients: document.querySelector("#addClientForm"),
			employees: document.querySelector("#addEmployeeForm"),
			equipment: document.querySelector("#addEquipmentForm")
		};
		for (const [kind, form] of Object.entries(managementForms)) {
			form.addEventListener("submit", async (event) => {
				event.preventDefault();
				const submitButton = form.querySelector("button[type=submit]");
				const status = document.querySelector(`[data-catalog-status="${kind}"]`);
				submitButton.disabled = true;
				status.textContent = "A guardar...";
				try {
					await managementCatalogs[kind].create();
					form.reset();
					await loadManagementPage(kind, 1);
					void refreshEntryCatalogs();
				} catch (error) {
					status.textContent = `Não foi possível adicionar o registo: ${error.message}`;
				} finally {
					submitButton.disabled = false;
				}
			});
		}

		for (const button of document.querySelectorAll("[data-data-tab]")) {
			button.addEventListener("click", () => {
				activeDataTab = button.dataset.dataTab;
				for (const tab of document.querySelectorAll("[data-data-tab]")) {
					tab.setAttribute("aria-selected", String(tab === button));
				}
				for (const panel of document.querySelectorAll("[data-data-panel]")) {
					panel.hidden = panel.dataset.dataPanel !== activeDataTab;
				}
				void loadManagementPage(activeDataTab, managementState[activeDataTab].page);
			});
		}

		for (const button of document.querySelectorAll("[data-catalog-page]")) {
			button.addEventListener("click", () => {
				const kind = button.dataset.catalogPage;
				void loadManagementPage(kind,
					managementState[kind].page + Number(button.dataset.pageStep));
			});
		}

		for (const rows of document.querySelectorAll("[data-catalog-rows]")) {
			rows.addEventListener("click", async (event) => {
				const button = event.target.closest("[data-delete-catalog]");
				if (!button) return;
				const kind = button.dataset.deleteCatalog;
				const recordName = button.dataset.recordName;
				if (!window.confirm(`Marcar "${recordName}" como eliminado?`)) return;

				button.disabled = true;
				try {
					await managementCatalogs[kind].remove(Number(button.dataset.recordID));
					await loadManagementPage(kind, managementState[kind].page);
					void refreshEntryCatalogs();
				} catch (error) {
					document.querySelector(`[data-catalog-status="${kind}"]`).textContent =
						`Não foi possível eliminar o registo: ${error.message}`;
					button.disabled = false;
				}
			});
		}

		document.querySelector('[data-window-target="addDataWindow"]')
			.addEventListener("click", () => {
				void loadManagementPage(activeDataTab, managementState[activeDataTab].page);
			});

		entryListRows.addEventListener("click", (event) => {
			const deleteButton = event.target.closest("[data-delete-entry]");
			if (deleteButton) {
				const entryID = Number(deleteButton.dataset.deleteEntry);
				if (!window.confirm(`Marcar a entrada ${entryID} e os seus detalhes como eliminados?`)) {
					return;
				}
				deleteButton.disabled = true;
				ServerReq.deleteEntry(entryID).then(() => loadEntryPage(currentPage)).catch((error) => {
					entryListStatus.textContent = `Não foi possível eliminar a entrada: ${error.message}`;
					deleteButton.disabled = false;
				});
				return;
			}
			const button = event.target.closest("[data-print-entry]");
			if (!button) return;
			const entry = entrySummaries.get(Number(button.dataset.printEntry));
			if (entry) void printEntry(entry, button);
		});

		previousPageButton.addEventListener("click", () => loadEntryPage(currentPage - 1));
		nextPageButton.addEventListener("click", () => loadEntryPage(currentPage + 1));
		 document.querySelector('[data-window-target="entryListWindow"]')
			.addEventListener("click", () => loadEntryPage(currentPage));

		const status = document.createElement("p");
		status.setAttribute("role", "status");
		saveButton.parentElement.appendChild(status);

		backupButton.addEventListener("click", async () => {
			if (!window.confirm("Criar uma cópia de segurança da base de dados agora?")) return;
			backupButton.disabled = true;
			backupStatus.textContent = "A criar backup...";
			try {
				const result = await ServerReq.createBackup();
				backupStatus.textContent = `Backup criado: ${result.fileName}`;
			} catch (error) {
				backupStatus.textContent = `Falha no backup: ${error.message}`;
			} finally {
				backupButton.disabled = false;
			}
		});

		saveButton.addEventListener("click", async () => {
			saveButton.disabled = true;
			status.textContent = "Saving...";

			try {
				const result = await ServerReq.createEntry(readEntryForm(windowElement));
				resetEntryForm(windowElement);
				status.textContent = `Entry ${result.entryID} saved.`;
				void loadEntryPage(1);
			} catch (error) {
				status.textContent = error.message;
			} finally {
				saveButton.disabled = false;
			}
		});

		ServerReq.health().then(async () => {
			status.textContent = "Loading obras and resources...";
			await loadCatalogs(windowElement, employeeNames, equipmentNames);
			await loadEntryPage(1);
			status.textContent = "Connected to the server.";
		}).catch((error) => {
			status.textContent = `Unable to load server data: ${error.message}`;
		});
	}

	if (document.readyState === "loading") {
		document.addEventListener("DOMContentLoaded", initializeEntryForm);
	} else {
		initializeEntryForm();
	}
})();
